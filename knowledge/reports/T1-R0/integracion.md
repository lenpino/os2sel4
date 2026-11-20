# T1-R0 · Informe de integración

**Corte inspeccionado.** `main` en `da0c55c`, con el cierre técnico `f7276d6` en su ascendencia. El acta fija la cobertura semántica de D-205, D-211, D-275, D-277 y D-278. La cobertura restante conserva su grado documentado. El fallo inicial de `s3` conserva causa indeterminada. [Acta T0](../T0-integracion/cierre-T0.md)

## Reutilización

| Pieza T0 | Contrato para T1 |
| --- | --- |
| Extracción R2 | Reutilizar lectores y localizadores literales. Su punto de entrada inventaría el corte entero. R1 deberá alimentar un conjunto delimitado desde Git. |
| `Sources` | Reutilizar pruebas de commit, ascendencia, blob y cita única. R1 añade reglas de autorización, condiciones y correspondencia entre ámbito y cierre. |
| Esquemas `batch`, `candidates` y `context` v1 | Mantenerlos como formatos de conocimiento, inferencias y consulta. El manifiesto de coordinación tiene versión propia e independiente. |
| `validate` y `effective` | Reutilizar integridad, vigencia por disposición y ámbito, índices y cadena de evidencia de bugs. R2 añade comprobación de diferencias semánticas frente a la base y del acto humano para cada promoción. |
| Consultas T0 | Conservar las seis operaciones y sus regresiones. R3 deberá elegir una única publicación íntegra al iniciar la consulta. El lector actual carga archivos fijados al piloto y R2. |
| `atomic_json` | Reutilizable para escritura de un artefacto con reemplazo atómico. R3 requiere una transición única y con comparación de base para toda la publicación. |

[Extractor](../../extraction/extract.py) · [Almacenamiento y fuentes](../../validation/storage.py) · [Validador](../../validation/validate.py) · [Vigencia](../../validation/evolution.py) · [Consultas](../../query/context.py) · [Esquemas v1](../../schema/v1)

## Evidencia de cierre y auditoría

| Observación | Consecuencia verificable |
| --- | --- |
| H6b tiene la Spec en `3934682`, aprobación condicionada en `9b6949d`, incorporación de condiciones en `fdf9fef` y cierre de R3 en `b40448e`. | Aceptar esos actos con su ámbito. Una entrada que aporte solo cierre de R3 resulta insuficiente para acreditar el cierre definitivo de la Spec completa. |
| S12 tiene aprobación de R1–R6 y un registro de cierre que señala R5 `42e46bb` y R6 `80fdde2`, con resultados de CI y comparación. | Conservar aprobación, cierre, revisiones citadas y alcance. Se comprobó que R5 es ancestro de R6 y que `7a8e37c` documenta el cierre definitivo aguas abajo de ambos. R1 debe fijar el corte técnico reconocido y la cita de ese acto documental. |
| La auditoría incremental de bugs registra cobertura y commit revisado. El informe de verificación de BUG-008 acredita ese sujeto y corrección. | Conservar sujeto y alcance de cada acto. Mantener el expediente BUG-001/BUG-008 cuando la bitácora y el informe individual permitan conclusiones distintas. |
| En T0 v1 los actos tipados son implementación, verificación y cierre. La detección se conserva en la fuente y en el estado documentado del hallazgo. | R2 preservará esta distinción. Hay que acreditar la autoridad de cierre en la fuente además de pasar el control de evidencia de T0. |

[Bitácora](../../../docs/sesiones/2026-11-02.md) · [Spec H6b](../../../docs/specs/H6b.md) · [Spec S12](../../../docs/specs/S12.md) · [Índice de auditoría](../../../docs/revision-bugs/README.md) · [Verificación de BUG-008](../../../docs/revision-bugs/cierre-bug008-2026-11-13.md) · [Expedientes T0](../T0-R4/resultado.md)

## Manifiesto

El [esquema](manifiesto.schema.json) describe el candidato y usa JSON Schema 2020-12. Los controles de contenido y Git pertenecen al contrato. La plataforma puede verificar forma sin que ello acredite autoridad, igualdad de hashes ni ascendencia.

- `base.commit` y `base.manifest` fijan identidad y huella de la publicación predecesora. Para arrancar desde T0, la base es `da0c55c` y su referencia es `knowledge/reports/T0-integracion/manifiesto.json` en ese commit. Verificar también el acta definitiva, que acredita el estado final de CI, y resolver el manifiesto R6 en su corte original. Para una base recuperada, usar la identidad de publicación nueva, su registro de recuperación y los cortes del contenido restaurado.
- `base.advance_commit` es el corte consumido por la última actualización ordinaria. `base.source_cut` acota procedencia. Para una actualización ordinaria, `range` parte del primero y termina en `spec.closure_commit`. En seguimiento, parte del segundo y termina en `source_cut`; la publicación resultante conserva el avance ordinario. `followup.origin_publication` debe resolver a una publicación aceptada del mismo cierre.
- `artifacts` referencia delta y clasificación de alcance, dependencias, conocimiento v1 con índices, candidatas v1 y resultado determinista de validación. Verificar rutas relativas normalizadas, archivos regulares, hashes y artefactos mutuamente coherentes. Conservar exclusiones pendientes, condiciones de evidencia y ámbitos supervivientes. El resultado determinista de validación identifica los insumos y artefactos que comprobó. Los controles sobre el manifiesto completo se registran en el expediente exterior para evitar una dependencia circular.
- Serializar el candidato como UTF-8 con claves ordenadas, dos espacios de sangría y salto de línea final. Ordenar condiciones por localizador de condición y fuentes faltantes por fuente, ámbito y motivo. Rechazar duplicados por identidad lógica. Las huellas se calculan sobre bytes. Mantener métricas y diagnósticos volátiles fuera de esos bytes.
- La aprobación de publicación vive junto al manifiesto en la revisión publicada. Cita el acto humano y fija `candidate_sha256` y la base exacta; la comprobación previa compara ambos valores con el candidato validado. Así la revisión publicada puede apuntar al candidato y a su aprobación sin autorreferencias.

## Decisiones de diseño y riesgos pendientes

La autorización de R0 acepta la recuperación con una identidad de publicación nueva y procedencia del contenido restaurado. R0 documenta ese contrato, la reutilización del esquema v1 y la propuesta de un manifiesto operativo versionado por separado. La aprobación de estos entregables queda en la puerta arquitectónica.

| Riesgo | Respuesta y decisión pendiente |
| --- | --- |
| Aprobación parcial, fuente posterior o versión ambigua | R1 verifica casos representativos del proyecto y escala los actos cuyo alcance o autoridad precisan interpretación. |
| Cambios ajenos al avanzar el corte, o dependencia sin cobertura suficiente | R1 registra la procedencia y lo pendiente. R2 preserva el ámbito anterior hasta acreditar la interpretación y somete cualquier promoción al arquitecto. |
| Informe de auditoría tardío o evidencia de otro sujeto | R2 valida alcance y atribución antes de promover estados. El seguimiento requiere autorización expresa. |
| Publicadores aislados o pérdida de trazabilidad al recuperar | La referencia Git compartida queda como propuesta. R3 deberá acreditar su ubicación, el control de escritores, la recuperación de objetos y el cambio atómico, además de ensayar competencia y fallos. |
| Costo creciente al validar o consultar | R1 delimita la extracción. R2 comprueba la regresión con insumos afectados y reutiliza los controles v1. R4 mide el ciclo completo y verifica el costo de los pasos que dependan del tamaño de la publicación. |

A8.2/D-278 y BUG-001/BUG-008 siguen abiertos. Se conserva su valor como regresiones de incertidumbre y atribución. La selección de la Spec de ensayo, la autorización de R1 y la adopción del mecanismo de publicación se resuelven en sus propias puertas.

## Cobertura de los entregables

| Obligación de R0 | Documento |
| --- | --- |
| Contrato incremental, acreditación de cierre, dependencias y auditoría Codex | [Contrato operativo](contrato.md) |
| Identidad de publicación, concurrencia, transacción, reintentos y recuperación | [Política de publicación y recuperación](contrato.md#publicación-y-recuperación) |
| Estados, rechazo y reanudación desde una sesión nueva | [Modelo de estados](estados.md) |
| Estructura de manifiesto y controles de forma | [Esquema propuesto](manifiesto.schema.json) |
| Integración con T0, decisiones pendientes, riesgos y verificaciones | Este informe |
| Casos positivos y negativos, asignación por ronda y alcance de R1 | [Plan y pruebas](plan-r1.md) |

## Verificación y estado Git

- Pasaron las 71 regresiones con `python3 -B -m unittest discover -s knowledge/tests`.
- Pasaron 14 casos sintéticos de estructura con un validador JSON Schema 2020-12. Cubrieron candidatos ordinarios, seguimiento, campos de evidencia obligatorios, versión y formato de huellas. Los controles de Git y autoridad corresponden a R1, los de vigencia y atribución a R2 y los de concurrencia y recuperación a R3.
- Se comprobaron los 55 hashes de R6 en `7930927`, la identidad byte a byte del traslado R2, la ascendencia del corte técnico de T0 y los cortes de cierre citados de S12.
- La CI funcional aprobada consta en el acta de T0. La CI de cierre de T1 corresponde a una ronda posterior.

R0 presenta cinco archivos nuevos bajo `knowledge/reports/T1-R0/`. El alcance del commit se comprueba por rutas. El informe de entrega registra su OID y el estado del árbol después de confirmar el commit.
