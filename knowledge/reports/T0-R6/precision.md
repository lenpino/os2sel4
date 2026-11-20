# Revisión de la precisión estricta del piloto

En las siete preguntas de R5 la metadata devolvió 47 rutas contadas por consulta. Las 28 obligatorias de la referencia estaban presentes. El 59,6 % es una precisión estricta frente a esas 28 rutas. Las 19 adicionales proceden de las 6 rutas de límites, las 6 de medición y las 7 de selector enumeradas abajo. La vía documental devolvió 34 rutas y alcanzó 82,4 % con el mismo criterio. R6 conserva la selección. [Resultados R5](../T0-R5/mediciones.json) · [Resultados R6](mediciones.json)

Las rutas adicionales aparecen por tres causas observables. Cada tema incorpora sus fuentes de evidencia y procedencia, la consulta sigue relaciones cercanas entre disposiciones y evidencia, y el paquete agrega vistas documentales para orientar la preparación. El recuento por ruta usa los testigos textuales de R4C. Los controles de capturas son adicionales a esos testigos, por lo que una captura necesaria puede computar como ruta adicional.

| Consulta | Referencia adicional | Evaluación para la pregunta |
| --- | --- | --- |
| Límites | Captura LDT2 del 16b | Útil. Acredita tiles completos y el último tile parcial. Es exigida por el control de observaciones aunque la métrica por ruta la cuente como adicional. |
| Límites | Manifiesto del 17 | Útil. Identifica la corrida del pedido de 5000 bytes. |
| Límites | Manifiesto del 17b | Útil. Identifica la corrida de la precisión del entorno y el binario declarado. |
| Límites | Manifiesto del 18 | Redundante para el cambio histórico del límite. Es procedencia de una confirmación posterior. |
| Límites | Fixture LDTD | Útil. Distingue la relación comprobada de los tamaños crudos excluidos. |
| Límites | README de la prueba H6b | Útil. Acota la variante, la imagen y los criterios de la comparación. Llega como vista de la prueba LDTD. |
| Medición | Fila del selector en `docs/fuentes.md` | Potencialmente equívoca. El enlace de evidencia del selector arrastra una ficha que aún describe la repetición como pendiente. La ficha documenta ese momento y D-278 (6) acredita el cumplimiento posterior. |
| Medición | Captura LDTD del 17 | Potencialmente equívoca si se toma como respaldo temporal. El pasaje recuperado contiene el selector del hilo inicial, sin medida del cerrojo. Llega por la conexión entre D-278 (6) y D-278 (2). |
| Medición | Manifiesto del 17 | Útil para la procedencia de la primera corrida. El tiempo consta en D-278. |
| Medición | Manifiesto del 17b | Útil para identificar la segunda corrida. Sus tiempos proceden de D-278. |
| Medición | Manifiesto del 18 | Útil para identificar el cierre dual. Los tiempos se recuperan de H6b. |
| Medición | Regla de escritores A8.2 | Redundante para los tiempos porque el protocolo ya aparece en D-277. Llega por la vista de componente y sirve si se revisan permisos de escritura. |
| Selector | Captura LDTD del 17 | Útil como primera observación en el hilo inicial. Para afirmar estabilidad hacen falta las ejecuciones posteriores. |
| Selector | Manifiesto del 17 | Redundante en una respuesta breve centrada en el cumplimiento de la repetición. |
| Selector | Segunda captura LDTD del 17b | Útil. Distingue dos ejecuciones de la misma campaña. |
| Selector | Primera captura LDTD del 17b | Útil. Aporta las observaciones de la campaña en la que se documentó el cumplimiento. |
| Selector | Manifiesto del 17b | Útil. Une las dos salidas de la campaña con su binario declarado. |
| Selector | Manifiesto del 18 | Útil. Identifica el binario y la pareja posterior utilizada para confirmar la observación. |
| Selector | README de la prueba H6b | Redundante para el valor y las ejecuciones, que ya constan en capturas, manifiestos y H6b. |

El balance es de **13 referencias útiles, 4 redundantes para su pregunta y 2 potencialmente equívocas**. Las dos últimas son citas localizables y el riesgo está en su asociación con una pregunta de tiempos. Son candidatas a revisión de presentación. En una revisión futura conviene acordar por pregunta qué rutas y pasajes se aceptan como complementarios y medir por separado omisiones, pertinencia y errores de atribución. El conjunto de precondiciones y evidencias requeridas conserva prioridad sobre la reducción de rutas.
