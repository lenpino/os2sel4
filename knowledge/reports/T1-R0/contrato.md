# T1-R0 · Contrato operativo

**Estado.** Propuesta para la puerta de T1-R0. Describe el comportamiento exigido a las rondas siguientes.

## Autoridad y entradas

La decisión arquitectónica de T1 v1.0 autoriza la elaboración de R0. Las fuentes originales conservan autoridad. El arquitecto acredita el cierre, autoriza el ámbito y aprueba una versión exacta del candidato. El agente de conocimiento prepara, contrasta y presenta el lote. Codex aporta el registro de auditoría. La autoridad que decide el cierre de un bug debe quedar identificada en su fuente.

Cada actualización ordinaria declara el ID de la Spec, su versión aprobada, el ámbito autorizado, las condiciones y su cumplimiento o excepción explícita, el commit de cierre y sus citas. Una cita identifica commit Git completo, ruta y extracto literal único. Se comprueba tipo de objeto, disponibilidad, procedencia y relación entre revisiones. Un registro posterior puede acreditar retrospectivamente un cierre si identifica explícitamente el mismo ámbito y commit. Los títulos, etiquetas Git y estados abreviados son pistas de búsqueda. Debe conservarse la distinción entre aprobación de diseño, aprobación condicionada, realización de una ronda y cierre definitivo del ámbito autorizado. Si varios commits completan el cierre, se identifica el corte que los contiene y la evidencia de que el proyecto lo reconoce como definitivo.

### Procedimiento de acreditación del cierre

1. Localizar la Spec y el acto de aprobación en el repositorio. Fijar la versión aprobada y el texto aplicable mediante citas. Comprobar que el acto identifica la Spec, la autoridad competente y el ámbito aprobado.
2. Enumerar las condiciones de aprobación y contrastar su cumplimiento en el cierre. Para cada condición incumplida, exigir una excepción expresa que identifique ese mismo ámbito. Una aprobación limitada a una ronda se registra con ese alcance.
3. Localizar el acto definitivo y los commits que acredita. Comprobar que las entregas citadas están contenidas en el corte de cierre, que la versión aprobada se relaciona con ese corte y que los cambios normativos posteriores tienen su propia aprobación. Registrar por separado el corte técnico y la revisión que contiene el acta.
4. Comprobar existencia, tipo y ascendencia de los commits, y que cada cita aparece una sola vez en su objeto Git. Comparar ámbito aprobado, ámbito cerrado y ámbito del lote. Ante una discrepancia o una fuente faltante, detener la operación afectada y dejar un diagnóstico para el arquitecto.

### Base y cortes Git

La actualización fija la publicación predecesora, la versión de conocimiento v1, los commits inicial y final del delta, el corte de fuentes, el estado de auditoría y las fuentes faltantes. Son identidades distintas. Para T0, la base inicial se ancla en el acta `da0c55c`, el corte técnico `f7276d6`, el manifiesto R6 en `7930927` y los artefactos del traslado R2 identificados por sus citas y hashes. Se conserva cada referencia en su corte original. El corte técnico es el punto de partida ordinario del primer delta. Cualquier ensayo que parta de una base anterior utiliza una publicación recuperada y un espacio de trabajo aislado bajo autorización propia.

## Delta y dependencias

Verificar que el inicio del delta es el corte de avance de la predecesora y que es ancestro del cierre. Para una actualización ordinaria nueva, el cierre debe avanzar el corte. El corte de fuentes puede ser posterior cuando contiene el acta o la auditoría y debe contener tanto el extremo del delta como los commits citados. Una divergencia de historia requiere diagnóstico y una nueva base autorizada.

Enumerar adiciones, modificaciones, retiradas y renombres entre los extremos fijados. Clasificar cada cambio como propio de la Spec, ya publicado, de otra Spec, documental relacionado, de actualización independiente o ambiguo. Conservar localizadores y la justificación. Llevar un registro persistente de asuntos ajenos, diferidos o ambiguos con su rango original, para que avanzar el corte no haga desaparecer trabajo pendiente. Un cambio de otra Spec requiere acreditar su propio origen y autorización para incorporarlo mediante un lote posterior. La ambigüedad que afecta la vigencia requiere decisión del arquitecto.

Extraer primero identidades, revisiones, texto literal, relaciones declaradas y otros datos explícitos. Recuperar dependencias a partir de referencias y del ámbito acreditado, consultando el índice y fuentes primarias pertinentes. Registrar para cada dependencia su cobertura anterior, las revisiones consultadas, la regla o inferencia de enlace, el alcance reconstruido y el resultado. Las relaciones derivadas identifican una regla reproducible. Las inferidas permanecen como candidatas hasta que la autoridad las acredite.

Para una modificación parcial, conservar las redacciones anterior y nueva y registrar la diferencia normativa, ámbitos sustituidos y supervivientes, precondiciones, excepciones, evidencia e incertidumbres. Una promoción de cobertura exige validación y aprobación de la disposición y el ámbito exactos. Si falta una fuente crítica o queda una duda normativa crítica, preservar el estado válido de ese ámbito, registrar la incertidumbre consultable y elevarla. Las partes independientes pueden constituir un candidato coherente bajo alcance explícito y aprobación propia. Las dependencias excluidas permanecen en el registro pendiente.

La reconstrucción histórica progresiva conserva su propia cola, corte y autorización. T1 recupera las dependencias necesarias para interpretar el cambio y deja trazado el ámbito consultado.

## Auditoría Codex

Registrar estado `pending` o `recorded`, alcance y, cuando esté disponible, informe versionado y commit revisado. Un informe puede cubrir un subconjunto del cierre. Su cobertura no se extrapola. Toda transición de bug requiere un acto acreditado. Un informe sin hallazgos registra únicamente lo observado dentro de su cobertura. En el flujo ordinario se prefiere disponer del informe antes de publicar. Un lote aprobado puede declarar auditoría pendiente, con motivo y ámbito explícitos.

Cada acto declara el ID del bug, etapa, autoridad, cita y alcance. Detección acredita hallazgo. Implementación identifica la corrección y su commit. Verificación acredita el resultado observado para esa corrección en el entorno y precondiciones declarados. Cierre cita el acto competente y la verificación que lo sustenta. Una postergación se registra con su decisión, sin promover el estado a verificado o cerrado. Cada vínculo de implementación, verificación y cierre se comprueba contra el mismo sujeto. T0 v1 valida esas etapas y la cadena de evidencia. La detección conserva su fuente y el estado documentado de origen.

Si llega una auditoría posterior, abrir un lote de seguimiento con autorización expresa, la publicación de origen, la misma Spec y cierre, la base vigente y las fuentes nuevas. El seguimiento conserva el corte ordinario de avance. Su delta de fuentes va del corte de fuentes de la base a un corte recuperable que contiene el informe. Ambos extremos pueden coincidir si la fuente ya estaba disponible pero pendiente de atribución. Los cambios ajenos identificados en ese rango se clasifican y conservan. Resolver los actos antes de promover estados. Si un informe verifica BUG-008, ese resultado queda en BUG-008 aunque la bitácora agrupe su cierre con BUG-001.

## Preparación, revisión y validación

Usar el [modelo de estados](estados.md). Persistir el manifiesto, los artefactos candidatos, los resultados de validación y, si se interrumpe la sesión, un checkpoint con objetivo, entradas, progreso, incertidumbres, pendientes y próxima actividad autorizada. Al retomar, recuperar las fuentes desde Git y verificar identidades y hashes. Una corrección tras revisión crea un candidato nuevo y requiere las validaciones y aprobaciones aplicables a esos bytes.

Validar los registros v1, los localizadores, las referencias y los estados de vigencia y bugs. Comparar con la base y exigir que toda diferencia semántica esté respaldada por el ámbito autorizado. Las consultas de regresión preservan D-278 por disposición, las precondiciones LDT (igual prioridad, último escritor bajo cerrojo y límites de comparación de LDTD), A8.2/D-278 y la atribución BUG-001/BUG-008. La aprobación identifica la base y el hash del manifiesto candidato. La aprobación de metadata y la de sus fuentes se acreditan por separado.

Persistir métricas de medición y de revisión fuera de los bytes deterministas. Registrar tokens iniciales, recuperados, semánticos, de revisión y salida, tiempos por fase, documentos, dependencias, cambios de relaciones, incertidumbres, errores y pruebas. Distinguir medidas, estimaciones y valores no disponibles. El ensayo de R4 compara el ciclo completo contra una vía documental para el mismo alcance.

## Publicación y recuperación

La unidad visible es una revisión completa e inmutable de conocimiento. Comprende el manifiesto candidato, los artefactos e índices y la aprobación. Los lectores resuelven una sola vez la identidad vigente y consultan todos los componentes desde ella. Una publicación indica la identidad exacta de su predecesora. El manifiesto candidato es determinista y su hash identifica los bytes revisados. La identidad Git de la revisión publicada incluye la aprobación por separado para evitar que el candidato se refiera a su propio hash.

El registro de publicación identifica la operación, la predecesora, el objeto que contiene el conocimiento visible, su huella y sus cortes de avance y procedencia. En una actualización ordinaria o de seguimiento esos datos proceden del candidato aceptado. En una recuperación el registro identifica la publicación que entregó el contenido restaurado y el acto de autorización. La identidad de publicación se obtiene del commit que contiene el registro. Los bytes del registro se fijan antes de calcular ese OID.

Se propone para R3 una referencia Git dedicada y un único cambio atómico con comparación del valor esperado, como `git update-ref <ref> <nueva> <esperada>`. Su repositorio designado debe ser común a los publicadores autorizados. La actualización debe ejecutarse contra esa referencia compartida. El canal y el control de quién puede modificarlo deberán quedar acreditados antes de habilitar publicación. La cadena de commits debe mantener recuperables la predecesora y las publicaciones anteriores.

Antes del cambio visible, validar todos los artefactos, referencias, regresiones, reproducibilidad y aprobación. Materializar completamente la nueva revisión y verificar sus hashes. Si la comparación atómica falla, conservar la vigente y volver a preparar sobre la base actual con revisión y aprobación nuevas. Un fallo previo al cambio deja visible la base. Ante una interrupción de resultado desconocido, leer la referencia y la cadena y determinar si la revisión candidata ya quedó publicada. Un reintento idéntico sobre la misma base produce los mismos bytes e IDs. Si ya fue aceptado, devuelve su publicación existente sin añadir otra revisión. Si fue retirado mediante recuperación, el diagnóstico indica ese estado y toda nueva adopción requiere autorización. Las revisiones anteriores deben seguir recuperables sin depender de reflogs locales.

Para recuperar tras un fallo, usar la última publicación íntegra y su manifiesto. Si una publicación visible requiere retirada, verificar el contenido válido anterior y obtener autorización del arquitecto para publicar una revisión de recuperación que lo reactive. La revisión de recuperación conserva como predecesora la identidad vigente al iniciar la operación y registra el contenido restaurado y el acto de autorización. Mover el puntero a esa identidad nueva mediante comparación atómica. Así se conserva el historial y una base anterior jamás vuelve a ser la identidad vigente. La revisión recuperada usa los cortes del contenido restaurado para volver a delimitar el trabajo pendiente. Si el puntero cambia durante esta operación, volver a diagnosticar. Las consultas actuales siguen disponibles en la base T0 durante el desarrollo.

La recuperación se considera verificada cuando las consultas conservan los resultados semánticos del contenido restaurado y su procedencia muestra la identidad nueva junto con el origen del contenido. El [plan de pruebas](plan-r1.md) incluye el rechazo de candidatos sobre la identidad anterior después de recuperar.

## Decisiones pendientes de la puerta

El arquitecto debe aprobar el contrato y la forma de acreditar el estado vigente. R1 recibirá la identificación de cierres, deltas y dependencias como entrada de trabajo. R2 tratará integración, vigencia y auditoría. R3 implementará el mecanismo aprobado y demostrará recuperación y concurrencia. El ensayo se autorizará en R4.
