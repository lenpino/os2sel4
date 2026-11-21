# T1 · Guía operativa para futuras Specs

El agente prepara y valida el expediente a partir de fuentes persistidas. El arquitecto acredita el cierre y el alcance de la Spec y aprueba el candidato exacto antes de cada publicación. Codex aporta el informe de auditoría. El operador autorizado ejecuta la transición en Git local. El propietario realiza la sincronización manual con Bitbucket después de aceptar los cambios. Los agentes tienen prohibido usar credenciales remotas, hacer `push` a Bitbucket o automatizar publicaciones. Las fuentes originales conservan la autoridad normativa. [Contrato operativo](../../../knowledge/reports/T1-R0/contrato.md)

## Antes y durante la Spec

1. Consultar la publicación local vigente, su identidad, el corte de avance y los ámbitos que interesan a la nueva Spec. Usar `entidad`, `vigencia`, `dependencias`, `impacto`, `preparar` o `incertidumbres`. Revisar los avisos de cobertura, las precondiciones y las fuentes primarias. Si `refs/knowledge/current` está ausente, la consulta resuelve el T0 aprobado. Una referencia presente e inválida devuelve error.
2. Registrar las decisiones y disposiciones aprobadas en sus fuentes originales, con ámbitos precisados, sustituidos y supervivientes. Mantener las observaciones, exclusiones y excepciones junto con el resultado y su entorno.
3. Conservar los actos de auditoría por sujeto. La detección, corrección, verificación y cierre tienen evidencias y autoridades propias. Para BUG-008 se consulta la evidencia individual. El expediente BUG-001/BUG-008 sigue abierto. [Guía de consultas T0](../../../knowledge/reports/T0-R6/guia.md)

Ejecutar los ejemplos desde el árbol de herramientas aprobado. `T1_REPO` identifica el repositorio Git local elegido para la operación. Las sesiones que compitan por una misma referencia deben usar ese mismo repositorio. Cada clon tiene su propia referencia. Las consultas funcionan con los objetos Git locales y sin conexión a Bitbucket.

```sh
python3 -B knowledge/publication/publish.py --repo "$T1_REPO" current
python3 -B knowledge/query/context.py --repo "$T1_REPO" --with-publication \
  preparar D-278 --objetivo 'Revisar el alcance del cambio'
```

## Al cerrar la Spec

1. Fijar ID, versión aprobada, alcance y commit de cierre definitivo. Registrar por separado el corte de fuentes y las citas de aprobación y cierre. Acreditar condiciones de una aprobación condicionada y una posible excepción expresa. Un cierre de ronda conserva el alcance de la ronda.
2. Fijar la predecesora a partir de `current`. El recibo de R1 usa `base` del resultado, con el commit, la huella y ruta del manifiesto y los cortes de fuentes y avance. Registrar además `publication.id` en el expediente del intento.
3. Preparar el recibo de R1 versionado en Git, indicando atribución por par de rutas, auditoría y fuentes ausentes. Para `recorded`, fijar el informe y la revisión revisada. Para `pending`, fijar el alcance y motivo. Dejar como ambiguo un cambio mixto que carezca de atribución acreditada.
4. Ejecutar R1. Conservar sus resultados en un expediente persistente específico del intento. Usar nombres nuevos al repetir una fase para preservar las salidas anteriores. [Formato R1](../../../knowledge/reports/T1-R1/resultado.md)

```sh
set -e
python3 -B knowledge/extraction/incremental.py --repo "$T1_REPO" \
  --authorization-commit "$T1_AUTH_COMMIT" --authorization-path "$T1_AUTH_PATH" \
  > "$T1_INTENTO/delta.json"
```

Con el delta generado, recuperar solo las dependencias primarias necesarias y preparar el expediente versionado de R2 con su huella, las unidades revisadas, impactos por disposición, evidencia calificada, asuntos diferidos y alcance de cobertura. Acreditar por separado las hipótesis de interpretación que deban convertirse en obligaciones. Los commits y rutas de los recibos los fija el operador a partir de las fuentes acreditadas. [Formato R2](../../../knowledge/reports/T1-R2/resultado.md)

```sh
set -e
python3 -B knowledge/integration/semantic.py --repo "$T1_REPO" \
  --delta "$T1_INTENTO/delta.json" \
  --review-commit "$T1_REVISION_COMMIT" --review-path "$T1_REVISION_PATH" \
  > "$T1_INTENTO/provisional.json"

python3 -B knowledge/publication/publish.py --repo "$T1_REPO" --timings prepare \
  --delta "$T1_INTENTO/delta.json" --provisional "$T1_INTENTO/provisional.json" \
  > "$T1_INTENTO/candidato.json" 2> "$T1_INTENTO/preparacion-ejecucion.log"
```

## Antes de activar

- Comparar con la predecesora los ámbitos, la vigencia, las redacciones históricas, la calificación de evidencia y las incertidumbres. Identificar los cambios exactos esperados en las consultas. Ejecutar los controles aplicables y comprobar reproducibilidad en una ejecución limpia. `prepare` regenera R2 y verifica los bytes del lote y la identidad de su base. `publish` comprueba que esa base siga vigente.
- Registrar el acto del arquitecto en Git, después de la revisión R2, con `base_publication_id` y el `candidate_sha256` emitidos por `prepare`. El recibo identifica la operación `publish`, la predecesora, la huella exacta como `target` y la cita del acto. Cada cambio de base o de bytes requiere nueva revisión y aprobación.
- Verificar el repositorio local elegido y que el expediente conserva los actos de aprobación, las fuentes y las huellas. Una actualización con auditoría pendiente conserva el motivo y requiere aceptación expresa de ese alcance. Un informe llegado después del cierre se archiva con su corte y su sujeto. La publicación de un seguimiento con el mismo cierre requiere un flujo acreditado para tal fin. [Procedimiento de aprobación R3](../../../knowledge/reports/T1-R3/resultado.md)

## Activación y verificación posterior

Ejecutar la activación local cuando el arquitecto haya aprobado el candidato exacto y la predecesora. El publicador verifica la vigencia de la base y activa la revisión completa mediante la actualización atómica de la referencia local.

```sh
python3 -B knowledge/publication/publish.py --repo "$T1_REPO" --timings publish \
  --delta "$T1_INTENTO/delta.json" --provisional "$T1_INTENTO/provisional.json" \
  --approval-commit "$T1_APROBACION_COMMIT" --approval-path "$T1_APROBACION_PATH" \
  > "$T1_INTENTO/publicacion.json" 2> "$T1_INTENTO/publicacion-ejecucion.log"

python3 -B knowledge/publication/publish.py --repo "$T1_REPO" current
```

Confirmar la identidad aceptada, su predecesora y la resolución de sus artefactos y citas. Repetir las consultas vinculadas al cambio. Verificar los ámbitos modificados, las condiciones de la evidencia y la conservación de lo ajeno al alcance. Registrar los resultados y la cobertura disponible para la próxima Spec. `show <id>` consulta una publicación por su identidad histórica.

| Incidencia | Acción |
| --- | --- |
| Cierre insuficiente, ámbito ambiguo o fuente crítica ausente | Registrar fuente, efectos y alternativas. Mantener la incertidumbre y detener el ámbito afectado. Continuar una parte independiente solo si mantiene un candidato coherente y tiene alcance acreditado. |
| Lote inválido o desfase de referencias | Registrar error y evidencia. Conservar la última publicación válida. Volver a generar y validar un candidato corregido. |
| Base obsoleta | Recuperar la publicación vigente y reconciliar el cambio. Acreditar el nuevo alcance y someter el candidato regenerado a aprobación. |
| Interrupción con resultado desconocido | Consultar primero la identidad vigente y el historial. Reintentar únicamente el mismo candidato acreditado. El resultado `already_accepted` identifica la publicación existente. |
| Retirada de una publicación | Fijar identidad vigente, destino anterior e integridad comprobada. Obtener un acto específico de recuperación y usar `recover` con esa base, destino y recibo. Verificar identidad nueva y contenido restaurado. |
| Referencia inválida o repositorio inaccesible | Detener la publicación y registrar el fallo del canal. Verificar las fuentes y el historial recuperable con el operador. |

[Recuperación R3](../../../knowledge/reports/T1-R3/resultado.md#recuperación-y-consultas)

## Sincronización manual por el propietario

El operador entrega al propietario la identidad de publicación, el OID Git exacto de `refs/knowledge/current` y el expediente aprobado. El propietario revisa los cambios y realiza manualmente el `push`. Registrar por separado la activación local y la confirmación del propietario de que se transfirió la referencia de publicación con ese OID.

Los commits de publicación cuelgan de `refs/knowledge/current`. Un `push` convencional de `main` y el refspec habitual de ramas pueden omitir esa referencia. Si el propietario decide distribuir la publicación por Git, debe transferir explícitamente la referencia y sus objetos y confirmar el OID disponible en el destino. Si el remoto rechaza esa referencia o existe una divergencia, conservar el estado local y registrar la sincronización como pendiente. Evitar sobrescribir una referencia divergente.

En un clon receptor, la publicación queda disponible cuando se incorpora la referencia explícita y `current` devuelve la misma identidad de publicación y el mismo OID. La confirmación del `push` establece la disponibilidad en el destino confirmado. Cada clon receptor verifica su propio estado antes de utilizarlo como vigente.

Una comprobación sobre dos repositorios aislados reprodujo el caso: el clon de ramas resolvió T0 y la transferencia explícita de `refs/knowledge/current` recuperó la misma identidad, el mismo OID y los mismos bytes que el repositorio publicador.

## Reanudación y medición

Persistir el objetivo, ID y corte de la Spec, base, cortes de fuentes y avance, fase alcanzada, artefactos y huellas, pruebas, pendientes, incertidumbres y próxima actividad autorizada. Al reanudar, leer el checkpoint y comprobarlo contra Git y la publicación vigente. Guardar las mediciones, diagnósticos y aprobaciones fuera de los bytes canónicos del candidato. Registrar tiempos por fase, fuentes y dependencias consultadas y cobertura de cada medición. Mantener como indisponibles los datos de tokens y revisión humana mientras carezcan de una medición directa. [Modelo de estados R0](../../../knowledge/reports/T1-R0/estados.md) · [Mediciones de R4](../T1-R4/mediciones-integrales-s12.json)
