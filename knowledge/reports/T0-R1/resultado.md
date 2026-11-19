# T0-R1 · Esquema v1 y validación sintética

R1 queda preparada para revisión del arquitecto. Pasaron 39 pruebas de aceptación. Dos repositorios sintéticos independientes produjeron exactamente los mismos bytes para el lote validado y sus índices.

## Base recuperable y autoridad

El commit de documentación `dd964f2` contiene T0 y los siete entregables de R0. Su padre es el corte aprobado `b40448e4e75035356b759e4c1613bb12cd3e0099`. Se recuperó T0 desde el objeto Git y su SHA-256 fue `d9f67225e9b52989efb847c602715439519c763bf4ac51f735f51a79b11e1141`. E0.6 incorpora la decisión del arquitecto al pie del informe. [Decisión de revisión de R0](../T0-R0/E0.6-riesgos.md)

**A8.2 y D-278 (3) constituyen un posible conflicto normativo pendiente de resolución arquitectónica.** Concierne a la retirada del bloque TIB al terminar un hilo. En la prueba análoga ambas disposiciones quedan marcadas `conflict` para el ámbito de salida del hilo. Una precisión posterior hereda la incertidumbre en ese ámbito. Los ámbitos independientes conservan su estado. El expediente real permanece en E0.6. Los datos de las pruebas son inventados.

## Contrato implementado

| Precisión aprobada | Representación y control |
| --- | --- |
| Disposición individual por decisión y revisión | Cada disposición identifica decisión, titular, clave lógica, commit y ámbitos. La identidad tiene la forma `decisión/clave@commit`, o `decisión/titular/clave@commit` para la disposición de una regla, contrato o Spec. Una cita independiente resuelve un extracto único por ruta y commit. Las claves puramente posicionales de línea se rechazan. |
| Cambios parciales | Una revisión declara exactamente los ámbitos que cambia. El índice conserva el punto anterior por cada ámbito, la precisión o sustitución, sus sucesores y los conflictos abiertos. En el ejemplo del entorno subsisten la pila y la reserva con sus citas originales. |
| Sustitución completa | El lote debe aportar una declaración normativa explícita que identifique las dos decisiones y relaciones que cubran todas las disposiciones y ámbitos anteriores aplicables que contiene el lote. Un ciclo, una rama incompatible sin expediente o una sustitución incompleta impiden aceptar el lote. |
| Rondas compuestas | La identidad se comprueba contra Spec, variante o enmienda opcional y número de ronda. En el ejemplo de H5, `H5/H5a/R0` y `H5/H5b/R0` conservan el mismo padre y dos identidades distintas. |
| Implementación, verificación y cierre | Para bugs, `implements`, `verifies` y `closes` requieren un acto individualizado, una cita del tipo apropiado y el ID del sujeto. La verificación referencia la implementación concreta. El cierre referencia la verificación concreta. Se comprueba la ascendencia de sus commits. El caso BUG-001/BUG-008 rechaza atribuir al primero la verificación del segundo, incluso si se intenta cambiar el sujeto de la evidencia. |
| Inferencias | El segundo esquema admite candidatos con `inferred` y `pending_review`. El validador puede comprobarlos contra el lote. La salida aceptada y sus índices se construyen exclusivamente desde la entrada aceptada. Una derivación admitida en v1 es la pertenencia de una ronda a su Spec mediante la regla reproducible `round-parent.v1`. |
| Incertidumbre | Un conflicto abierto cita sus dos disposiciones, ámbitos, severidad, motivo y fuente. Una referencia sin destino puede conservarse como literal en un expediente. Las relaciones publicables requieren extremos resolubles. Un alias compartido por dos conceptos requiere un expediente y se excluye del índice de equivalencias unívocas. |
| Reproducibilidad | El lote y los índices se serializan juntos en JSON UTF-8 con orden estable. Se ordenan también las colecciones internas. Un archivo temporal y un reemplazo atómico preservan el resultado anterior cuando falla la validación. |

**Elecciones de implementación.** Se usó JSON v1, Git y la biblioteca estándar de Python 3.11 o posterior. Se reutiliza la función pura `validar` de la revisión N3 para el subconjunto estructural que soporta. T0 resuelve las definiciones locales del esquema y comprueba los tipos de relación, referencias Git, identidad, alcance y autoridad. El lote incluye los trece tipos de entidad de T0. Los índices auxiliares permiten inspeccionar relaciones entrantes, alias aceptados y estado por disposición y ámbito. Toda la salida corresponde al commit de `batch.revision`. [Esquema del lote](../../schema/v1/batch.schema.json) · [Esquema de candidatos](../../schema/v1/candidates.schema.json) · [Validador](../../validation/validate.py) · [Vigencia](../../validation/evolution.py)

## Cómo repetir la validación

Desde la raíz del proyecto, la batería crea por sí misma un repositorio temporal con dos commits, una fuente renombrada y expedientes sintéticos. Verifica positivos, negativos y conservación del último resultado válido ante un error. [Casos](../../tests/test_v1.py) · [Constructor de fuentes sintéticas](../../tests/synthetic.py)

```sh
python3 -B -m unittest discover -s knowledge/tests -v
```

Para un lote v1 suministrado explícitamente, la interfaz es `python3 -B knowledge/validation/validate.py LOTE.json --repo REPOSITORIO`. La opción `--candidates ARCHIVO.json` valida los candidatos por separado. Con `--output ARCHIVO.json` se escribe la estructura aceptada con sus índices. Sin esa opción se verifica en memoria. Los errores devuelven código 1 y un diagnóstico que localiza el registro o campo inválido.

| Comprobación ejecutada | Resultado |
| --- | --- |
| Dos commits sintéticos reproducibles | Se obtuvieron `0b5575edc39dc24568b1fa808b17c458a6d2d04d` y `b0f6696c0021d0b7ff035b80cf0b75f07bf48024` en dos directorios independientes. |
| Dos ejecuciones del CLI con orden invertido y candidatos opcionales | SHA-256 idéntico del archivo completo en ambas ejecuciones, `4bf1a221d3bc0f764881e6451d15b1b16aec889adde4291909a0623c86bb8004`. La batería también permuta colecciones internas y cambia la semilla hash de Python. |
| Cruce de evidencias | Al reasignar `event-verify-eight` a BUG-001, el validador devuelve `event-verify-eight: evidencia incompatible con verifies de BUG-001`. Una cita de implementación tampoco puede acreditar una verificación. |
| Preservación del resultado | Una relación con destino inexistente y un JSON con clave duplicada fueron rechazados. El archivo aceptado de la ejecución anterior conservó sus bytes. |

## Límites y puerta de aprobación

El validador acredita que una cita existe de forma unívoca, que las identidades y revisiones son coherentes y que la evidencia declarada tiene el alcance requerido. La interpretación del texto, la confirmación de su autoridad y la completitud de las disposiciones incluidas requieren revisión humana. En particular, el índice expresa vigencia dentro del lote suministrado. Para las pruebas de atribución de bugs se usa un extracto individualizado que identifica un solo bug. Los casos reales con evidencia ambigua deben conservar su incertidumbre hasta que exista atribución suficiente.

R1 se ejercitó con fuentes sintéticas y con el código local de los validadores. La extracción histórica, la publicación de registros reales y la evaluación de cobertura de recuperación corresponden a rondas posteriores. La siguiente decisión del arquitecto es aceptar R1 o solicitar cambios antes de autorizar R2.
