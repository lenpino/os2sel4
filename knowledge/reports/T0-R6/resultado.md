# T0-R6 · Consolidación y preparación del cierre

Solicito aprobar la consolidación de T0 y decidir la integración con kal42 en una autorización separada. El piloto LDT reúne las cinco decisiones aprobadas para esta fase, los esquemas, metadata, validadores, seis consultas y pruebas. El cierre final permanece condicionado a la resolución de la reserva de CI o a una excepción arquitectónica explícita. [Guía del arquitecto](guia.md) · [Propuesta T1](T1.md) · [Alternativas para kal42](kal42.md) · [Manifiesto de línea base](manifiesto.json)

## Capacidades y cobertura verificadas

| Nivel | Qué está disponible |
| --- | --- |
| Semántica validada en el piloto | D-205, D-211, D-275, D-277 y D-278. R4C conserva 14 redacciones originales, 48 registros de disposición, 107 citas y 23 relaciones. Las consultas distinguen obligaciones por ámbito, antecedentes, evidencia y condiciones de aplicación. A8.2 y los expedientes de bugs se recuperan con su alcance documental. |
| Extracción sin interpretación completa | R2 identificó 278 decisiones en total, incluidas las cinco del piloto. Los otros 273 identificadores permanecen fuera de la reconstrucción. R2 también conserva entidades de Spec, ronda, regla, contrato y subsistema, texto extraído y referencias. La presencia de un identificador o de una relación extraída no establece vigencia. |
| Inventario | 1.224 entradas al corte documental de R2. El extractor clasificó 298 procesadas, 591 excluidas con motivo y 335 pendientes de lector. Las tres clases agotan ese inventario. |
| Fuentes pendientes | Las 335 entradas pendientes son un estado de R2. R3-A las clasificó por tipo y causa. El piloto leyó selectivamente evidencia entre ellas. La reconstrucción histórica general permanece pendiente. |

Los niveles se registran por objetivo de consulta. Las entidades o rutas reconocidas por R2 muestran el nivel disponible y su procedencia. Las consultas mixtas conservan la separación. Un resultado vacío o parcial no descarta obligaciones, dependencias o incertidumbres fuera del piloto. Un objetivo sin cobertura conocida produce un diagnóstico explícito. El campo `coverage` es compatible con los paquetes históricos v1 que preceden a su incorporación. [Extracción e inventario R2](../../records/T0-R2/extraction.json) · [Evaluación R3-A](../T0-R3-A/resultado.md) · [Lote R4C](../../records/T0-R4C/ldt.json)

La preparación de Spec mantiene las condiciones de LDTD, la precisión histórica de D-278, las operaciones del escritor y los estados provisionales de D-205. A8.2/D-278 sigue abierto por la retirada del bloque al terminar un hilo. BUG-001/BUG-008 sigue abierto para la evidencia individual de verificación y cierre de BUG-001. Las observaciones de R4 sobre el etiquetado del mínimo histórico de D-211, la clase de los enlaces de cumplimiento experimental y la selección de complementos siguen identificadas para revisión futura. [Auditoría R4](../T0-R4/resultado.md) · [Corrección R4C](../T0-R4C/resultado.md)

## Calidad y coste reproducibles

En las siete preguntas ambas vías conservan 51/51 testigos, 28/28 rutas obligatorias y 2/2 capturas. La precisión estricta por ruta sigue en 59,6 % para metadata y 82,4 % para lectura documental. Las 19 rutas adicionales de la metadata se contrastaron con las preguntas y sus citas. La cobertura de los testigos es equivalente en esta batería. La precisión por ruta y el coste de lectura son dimensiones distintas. [Revisión de las rutas adicionales](precision.md)

La línea base R5 queda congelada en **43.703 frente a 176.188 tokens**, una reducción de **75,2 %** para aquellas siete consultas. R6 añade el aviso de cobertura y mide **44.620 frente a 176.188 tokens**, una reducción de **74,7 %** dentro de las mismas preguntas. Ambas ejecuciones usan `gpt-tokenizer 3.4.0` y `o200k_base` para el modelo de referencia GPT-4o sobre el JSON completo. El tarball usado tiene SHA-256 `57004e95441a8aabc39296130c7263e9c5e440cee3f0b19111e561aefa3dada5`. [R5 congelada](../T0-R5/mediciones.json) · [R6 por consulta](mediciones.json)

Para comparar una revisión futura, conserve el commit de cada implementación, el corte de las fuentes, el conjunto de preguntas y expectativas, el método de lectura documental, el tokenizador y su versión. Compare por pregunta testigos, capturas, rutas requeridas y adicionales, estados, cambios parciales, citas verificadas y expedientes. Añada contrapruebas para demostrar que la selección sigue detectando omisiones críticas. Si cambia el conjunto de expectativas, vuelva a medir las dos vías con esa referencia y conserve el resultado anterior.

Registre por separado el coste del ciclo cuando esté disponible. Incluya tiempos de recuperación en frío y en caliente, generación y validación del paquete, revisión humana, reintentos, espera y publicación. Si se integra un modelo, registre tokens de entrada y salida, facturación, modelo y configuración que afecten el resultado. Las cifras actuales cubren tokens de paquetes locales y permiten medir el tiempo de armado con `--tiempos`. Quedan pendientes una medición de trabajo humano y una medición integral en un ciclo real de Spec.

```sh
python3 -B -m unittest discover -s knowledge/tests
python3 -B knowledge/query/evaluate.py --tokenizador /ruta/temporal/package > /tmp/t0-r6-mediciones.json
cmp /tmp/t0-r6-mediciones.json knowledge/reports/T0-R6/mediciones.json
python3 -B knowledge/pilot/ldt.py build --output /tmp/t0-r6-ldt.json
cmp /tmp/t0-r6-ldt.json knowledge/records/T0-R4C/ldt.json
python3 - <<'PY'
import hashlib, json
from pathlib import Path

manifest = json.loads(Path("knowledge/reports/T0-R6/manifiesto.json").read_text())
for artifact in manifest["artefactos"]:
    path = Path(artifact["ruta"])
    assert hashlib.sha256(path.read_bytes()).hexdigest() == artifact["sha256"], path
PY
```

## Verificación y puerta de aprobación

Pasaron 70 pruebas, 68 anteriores y dos de cobertura. Se verificaron los localizadores Git y la integridad del lote al reconstruir R4C. Una copia recuperada reprodujo el lote y los resultados comparativos byte a byte. Las pruebas comprueban que un fallo previo al reemplazo conserva la última publicación válida.

La CI general sigue pendiente. La regla kal42 conserva su alcance y el caso mínimo vuelve a atribuir el impedimento a las transcripciones históricas de R2. En la CI aislada, portabilidad pasa y la ejecución se detiene en kal42 antes de los builds A/B, análisis y arquitectura. Las tres alternativas se presentan por separado para decisión del arquitecto. [Alternativas](kal42.md) · [Caso mínimo](../T0-R4/resultado.md)

La consolidación R6 queda en revisión. La aceptación final de T0 y el inicio de T1 requieren autorización expresa. La propuesta T1 distingue el mantenimiento tras cada Spec aprobada de la incorporación histórica por lotes.
