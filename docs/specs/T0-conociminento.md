os2sel4 — Especificación T0

Reconstrucción, estructuración y validación del conocimiento arquitectónico

Versión: 1.0 — Propuesta para aprobación
Estado: Propuesta, no autorizada para ejecución
Responsable: Nuevo agente de gestión del conocimiento
Autoridad: Arquitecto del proyecto
Ámbito: Repositorio os2sel4 y sus artefactos técnicos versionados

1. Propósito

1.1. Objetivo

Construir una representación estructurada, verificable, trazable y mantenible del conocimiento técnico acumulado en os2sel4, que permita recuperar eficientemente la información necesaria para preparar nuevas especificaciones y ejecutar trabajos de desarrollo mediante agentes de inteligencia artificial.

El mecanismo debe reducir la necesidad de incorporar grandes cantidades de documentación en las ventanas de contexto, sin sacrificar la completitud ni la corrección de la información relevante.

El objetivo principal es garantizar la calidad del contexto utilizado por los agentes, evitando que su tamaño crezca proporcionalmente al conocimiento acumulado del proyecto.

T0 establecerá la línea base de conocimiento existente. Posteriormente, un proceso incremental actualizará esta representación después del cierre y aprobación de cada especificación.

1.2. Principios obligatorios

P1 — Autoridad documental. El repositorio y sus contratos aprobados conservan la autoridad. La metadata nunca sustituye las fuentes originales.

P2 — Trazabilidad. Toda relación semántica debe tener una procedencia identificable. Las afirmaciones normativas deben estar respaldadas por documentación aprobada.

P3 — No invención. Ninguna inferencia del agente puede convertirse automáticamente en una decisión, regla o contrato.

P4 — Conservación histórica. Las decisiones sustituidas, rechazadas o modificadas permanecen disponibles para auditoría, pero no deben presentarse como instrucciones vigentes.

P5 — Contexto mínimo suficiente. El mecanismo debe priorizar el conocimiento relevante y obligatorio, evitando información redundante o ajena a la tarea.

P6 — Reproducibilidad. La misma versión del repositorio, el mismo esquema y las mismas reglas de transformación deben producir una representación equivalente del conocimiento aceptado.

P7 — Incertidumbre explícita. Las ambigüedades y contradicciones deben registrarse. Nunca se resolverán silenciosamente.

P8 — Incrementalidad. El modelo debe admitir actualizaciones por Spec sin reconstruir todo el conocimiento.

P9 — Independencia tecnológica. La representación debe ser accesible sin depender de un proveedor específico de IA, una base vectorial o un modelo particular.

P10 — Complejidad justificada. No se introducirán capas, abstracciones, servicios o dependencias externas sin demostrar que son necesarios.

2. Alcance de T0

2.1. Trabajo incluido

El agente deberá:

Inspeccionar la organización real del repositorio.

Identificar las fuentes de conocimiento relevantes.

Reconstruir el inventario histórico de Specs, rondas, decisiones, reglas y contratos.

Identificar conceptos técnicos y subsistemas.

Construir relaciones entre los elementos identificados.

Determinar estados de vigencia cuando exista evidencia suficiente.

Detectar contradicciones, referencias inválidas, duplicidades y ambigüedades.

Producir metadata estructurada y consultable.

Implementar validaciones automáticas del modelo.

Preparar una interfaz inicial de consulta para el arquitecto.

Demostrar la recuperación de conocimiento mediante casos reales del proyecto.

Establecer una línea base de calidad y consumo de contexto.

2.2. Trabajo excluido

T0 no deberá:

Modificar decisiones arquitectónicas aprobadas.

Reescribir Specs históricas.

Corregir bugs funcionales.

Implementar funcionalidades nuevas de os2sel4.

Modificar el comportamiento de seL4, el monitor o sus servicios.

Resolver diferencias funcionales entre ArcaOS y os2sel4.

Reorganizar masivamente la documentación existente.

Instalar infraestructura RAG o bases vectoriales.

Automatizar completamente la generación de nuevas Specs.

Activar todavía el mecanismo incremental de cierre de Specs.

Modificar el proceso de revisión de bugs realizado por Codex.

Las situaciones que requieran alguna de estas acciones deberán registrarse como propuestas independientes.

3. Fuentes de conocimiento

3.1. Inventario inicial

El agente deberá descubrir las fuentes reales disponibles, evitando asumir nombres o ubicaciones que no hayan sido verificados.

Se considerarán, como mínimo, las siguientes categorías:

Fuente

Información esperada

Especificaciones Sx

Objetivos, contratos, alcance y aceptación

Rondas Rx

Implementación incremental y resultados

Decisiones D-xxx

Resoluciones arquitectónicas y su evolución

Reglas de arquitectura

Restricciones generales y particulares

Contratos ABI/API/IDL

Interfaces y comportamientos obligatorios

Documentación de diseño

Componentes, responsabilidades y dependencias

Sondas ArcaOS

Evidencia experimental

Fixtures y baselines

Resultados de referencia

Pruebas y CI

Verificación de comportamiento

Registro de bugs

Defectos, estados y posibles impactos

Código fuente

Implementación efectiva de los contratos

Historial Git

Procedencia, secuencia y cambios

El agente deberá registrar qué fuentes existen realmente, cuáles están incompletas y cuáles no pudo consultar.

3.2. Niveles de autoridad

La autoridad no se determinará simplemente por la fecha de un documento.

Se distinguirán:

Normativo: decisiones, reglas y contratos formalmente aprobados.

Especificación vigente: obligaciones contenidas en una Spec aprobada, considerando sus modificaciones posteriores.

Evidencia: resultados verificables de pruebas, observaciones y mediciones.

Implementación: comportamiento que puede observarse o inferirse del código.

Propuesta: alternativas todavía no aprobadas.

Histórico: decisiones o diseños que ya no tienen vigencia normativa.

Inferencia: interpretación generada por un agente que requiere confirmación.

La precedencia entre fuentes normativas deberá reconstruirse desde las reglas existentes del proyecto.

Si no existe una regla suficiente para resolver una discrepancia, el agente deberá declarar un conflicto.

El código implementado no prevalece automáticamente sobre un contrato aprobado. La documentación más reciente tampoco prevalece automáticamente sobre otra anterior.

4. Modelo de conocimiento

4.1. Entidades principales

El modelo deberá admitir, al menos, las siguientes entidades:

Entidad

Descripción

concept

Concepto técnico con identidad estable

subsystem

Subsistema o componente arquitectónico

spec

Especificación de desarrollo

round

Ronda perteneciente a una Spec

decision

Decisión arquitectónica

rule

Regla o restricción

contract

Contrato funcional, ABI, API o comportamiento

evidence

Evidencia documental o experimental

test

Prueba o mecanismo de verificación

bug

Hallazgo registrado en auditoría

artifact

Archivo, módulo o artefacto técnico

source

Fuente documental identificable

Cada entidad deberá poseer un identificador estable, un tipo y una referencia de procedencia.

No es obligatorio generar todas las entidades en T0 si una fuente carece de información suficiente. En ese caso debe registrarse la limitación.

4.2. Identidad de conceptos

Un mismo concepto puede aparecer bajo distintas denominaciones.

Por ejemplo:

Local Descriptor Table

LDT

Tabla local de descriptores

El agente deberá identificar equivalencias justificadas y asignar una identidad canónica.

Sin embargo, no deberá fusionar conceptos simplemente por similitud textual.

La distinción entre LDT, GDT, descriptor de segmento y selector debe conservarse.

Las fusiones ambiguas quedarán pendientes de revisión.

4.3. Taxonomía

Se utilizará una clasificación por áreas y subsistemas, pero se permitirán múltiples relaciones transversales.

La clasificación debe facilitar consultas como:

Conceptos relacionados con segmentación x86.

Decisiones que afectan a la gestión de hilos.

Contratos asociados a la personalidad OS/2.

Bugs que podrían afectar VIO/KBD.

Reglas aplicables a los servicios neutrales.

No se impondrá una jerarquía única si esa jerarquía pierde relaciones técnicas relevantes.

5. Relaciones semánticas

5.1. Relaciones iniciales

El modelo deberá admitir estas relaciones:

Relación

Significado

depends_on

Requiere otro elemento

affects

Tiene impacto sobre otro elemento

refines

Precisa un contrato anterior

supersedes

Sustituye expresamente una disposición anterior

contradicts

Presenta una incompatibilidad identificada

implements

Implementa un contrato o capacidad

verifies

Verifica un comportamiento determinado

evidenced_by

Cuenta con evidencia de soporte

belongs_to

Pertenece a un ámbito

related_to

Relación temática sin semántica más específica

introduced_by

Fue introducido por una Spec, decisión o cambio

reported_in

Hallazgo registrado en una fuente determinada

Las relaciones inversas podrán derivarse en las consultas sin duplicarse físicamente.

5.2. Relaciones explícitas e inferidas

Cada relación deberá clasificarse como:

explicit: aparece directamente respaldada por la fuente.

derived: se obtiene mediante una regla determinista documentada.

inferred: fue propuesta mediante interpretación semántica.

Las relaciones inferred deberán tener estado pending_review hasta su validación.

Las relaciones inferidas no podrán utilizarse como autoridad normativa en los paquetes de contexto aprobados.

5.3. Vigencia parcial

El modelo deberá soportar modificaciones parciales.

Ejemplo: D-278 precisa D-205 en un aspecto concreto de la paginación de la LDT.

Esto no implica que D-205 quede completamente sustituida.

Por lo tanto, una relación de precisión o sustitución deberá identificar la disposición afectada cuando la fuente permita hacerlo.

Queda prohibido invalidar decisiones completas por una modificación parcial sin evidencia explícita.

5.4. Contradicciones

El agente deberá diferenciar:

Contradicción confirmada entre disposiciones.

Posible contradicción que requiere interpretación.

Diferencia documental aparentemente resuelta por una decisión posterior.

Diferencia entre contrato e implementación.

Diferencia experimental entre ArcaOS y os2sel4.

No todas estas situaciones constituyen un error arquitectónico.

Las contradicciones no resueltas deberán permanecer visibles hasta su resolución autorizada.

6. Estructura de metadata

6.1. Formato

Se propone utilizar YAML para registros legibles y JSON para índices derivados cuando resulte conveniente.

El esquema final deberá ser versionado y validable automáticamente.

No se permitirá que cada ejecución invente campos nuevos sin una evolución explícita del esquema.

6.2. Ejemplo de decisión

Ejemplo ilustrativo, no registro definitivo:

schema_version: 1

id: D-278
type: decision
title: "Precisiones de segmentación y LDT"

status: approved

source:
  path: "ruta/verificada/en/T0"
  section: "seccion-verificada"
  commit: "475fa2b"

topics:
  - segmentation
  - ldt
  - tib
  - memory

relations:
  - type: refines
    target: D-205
    scope: "Mapeo de la LDT"
    provenance: explicit
    evidence:
      path: "ruta/verificada/en/T0"
      section: "seccion-verificada"

  - type: refines
    target: D-275
    scope: "Límites de descriptores"
    provenance: explicit
    evidence:
      path: "ruta/verificada/en/T0"
      section: "seccion-verificada"

Los valores de ejemplo no constituyen evidencia. El agente deberá sustituirlos exclusivamente por información comprobada.

6.3. Campos obligatorios

Toda entidad publicada deberá incluir:

Versión del esquema.

Identificador estable.

Tipo de entidad.

Fuente verificable.

Estado conocido o explícitamente indeterminado.

Versión o commit de referencia.

Toda relación publicada deberá incluir:

Origen.

Destino.

Tipo de relación.

Procedencia.

Evidencia o regla de derivación.

Estado de validación.

No se publicarán relaciones con referencias inexistentes.

6.4. Procedencia de afirmaciones

Cada afirmación normativa incluida en la metadata deberá poder rastrearse hasta una disposición concreta.

Cuando sea posible se conservarán:

Ruta del documento.

Sección o identificador interno.

Identificador de decisión o regla.

Commit del repositorio.

Intervalo de líneas o localizador estable.

Una ruta de archivo sin localización suficiente no se considerará evidencia adecuada para una relación normativa compleja.

7. Reconstrucción histórica de T0

7.1. Inventario

El agente deberá construir un inventario completo de las fuentes dentro del alcance.

El informe incluirá:

Cantidad de documentos identificados.

Tipos de documentos.

Identificadores detectados.

Documentos duplicados.

Referencias no resueltas.

Fuentes inaccesibles o incompletas.

La completitud del inventario debe comprobarse contra el conjunto de archivos descubiertos, no estimarse mediante el modelo de IA.

7.2. Extracción

El trabajo se ejecutará en dos niveles.

Nivel determinista: extracción de identificadores, referencias explícitas, rutas, commits, estados declarados y relaciones estructuradas.

Nivel semántico: identificación de conceptos, equivalencias, relaciones no explícitas y posibles inconsistencias.

El nivel semántico podrá generar candidatos, pero no modificar automáticamente los registros normativos confirmados.

7.3. Reconstrucción de vigencia

Para cada contrato o decisión afectada por cambios posteriores, el agente deberá:

Identificar la disposición original.

Recuperar las modificaciones relacionadas.

Determinar su orden y alcance cuando esté documentado.

Reconstruir la disposición vigente.

Conservar la cadena histórica.

Declarar las ambigüedades que impidan una conclusión segura.

No bastará con seleccionar la última decisión por número o fecha.

7.4. Resultado de incertidumbres

Toda situación no resuelta deberá clasificarse con severidad e impacto.

Se proponen:

blocking: impide construir un contrato vigente confiable para un ámbito crítico.

review_required: necesita validación humana, pero permite continuar en otros ámbitos.

informational: inconsistencia o ausencia documental sin impacto inmediato demostrado.

La severidad deberá estar justificada.

T0 no podrá ocultar problemas para conseguir una apariencia de completitud.

8. Validación del conocimiento generado

8.1. Validación estructural

Deberán implementarse pruebas automáticas que verifiquen:

Cumplimiento del esquema.

Identificadores únicos.

Referencias resolubles.

Relaciones válidas.

Ausencia de duplicados exactos.

Integridad de las rutas documentales.

Campos obligatorios completos.

Estados pertenecientes a enumeraciones válidas.

Coherencia de las revisiones de metadata.

8.2. Validación semántica

Deberán comprobarse:

Relaciones respaldadas por evidencia.

Modificaciones parciales tratadas correctamente.

Ausencia de sustituciones implícitas sin justificación.

Separación entre contratos, observaciones e inferencias.

Ausencia de decisiones rechazadas presentadas como vigentes.

Identidad consistente de los conceptos.

8.3. Pruebas de regresión del conocimiento

T0 deberá crear un conjunto inicial de pruebas que pueda reutilizarse después de cada actualización.

Se incluirán casos históricos representativos y casos sintéticos.

Como mínimo, deberán cubrir:

Decisión que precisa parcialmente otra decisión.

Decisión completamente sustituida.

Dos decisiones relacionadas sin precedencia.

Referencia inexistente.

Concepto con varios alias.

Conceptos parecidos que no deben fusionarse.

Contradicción sin resolver.

Hipótesis no aprobada.

Evidencia experimental que no constituye contrato.

Bug pendiente que afecta una capacidad posterior.

8.4. Casos reales obligatorios

Se recomienda incluir, previa verificación documental:

Las relaciones de D-278 con D-205, D-211, D-275 y D-277.

El ciclo de vida de los descriptores de pila y reserva TIB.

Las reglas de separación entre monitor y personalidad OS/2.

Una decisión relativa a semáforos o gestión de hilos.

Una Spec cerrada que incluya rondas, pruebas y bugs de auditoría.

Estos casos deben extraerse del repositorio real. No se utilizarán los resúmenes de conversaciones como sustituto de la evidencia primaria.

8.5. Auditoría de la salida inicial

Se deberá generar un informe que distinga:

Elementos confirmados.

Elementos derivados automáticamente.

Inferencias pendientes.

Contradicciones.

Referencias no resueltas.

Fuentes incompletas.

Riesgos de interpretación.

La aprobación de T0 requerirá que el arquitecto pueda inspeccionar las relaciones críticas y comprobar su procedencia sin reconstruir manualmente toda la investigación.

9. Interfaz de consulta para el arquitecto

9.1. Objetivo

El arquitecto debe poder utilizar el conocimiento reconstruido para preparar una nueva Spec sin conocer los detalles internos de su almacenamiento.

T0 implementará una interfaz mínima de consulta local.

No se requiere una interfaz gráfica.

9.2. Consultas mínimas

La herramienta deberá permitir:

Consulta de entidad

Recuperar una decisión, regla, contrato o concepto por identificador.

Consulta de vigencia

Mostrar el estado conocido de un elemento y las decisiones posteriores que lo modifican.

Consulta de dependencias

Recuperar las relaciones de un subsistema, capacidad o decisión.

Consulta de impacto

Identificar qué contratos, componentes o Specs están relacionados con un cambio propuesto.

Consulta de preparación

Construir un paquete preliminar de contexto para una nueva Spec.

Consulta de incertidumbre

Mostrar contradicciones, referencias incompletas y elementos pendientes de revisión relacionados con una capacidad.

9.3. Paquete de preparación de Spec

Dado un objetivo de desarrollo, el mecanismo deberá producir:

schema_version: 1

request:
  objective: "Implementar capacidad X"

repository:
  commit: "commit-verificado"

required_context:
  decisions: []
  rules: []
  contracts: []
  specifications: []

related_context:
  concepts: []
  components: []
  tests: []
  bugs: []

uncertainties: []

references: []

La estructura es ilustrativa y deberá formalizarse mediante un esquema.

Cada elemento recuperado deberá contener su identificador y referencia de procedencia.

La herramienta deberá distinguir contexto obligatorio de información complementaria.

Los paquetes de preparación no podrán presentarse como Specs aprobadas.

9.4. Política de recuperación

La selección de contexto deberá considerar, en este orden:

Contratos y restricciones obligatorias.

Dependencias directas.

Modificaciones posteriores relevantes.

Bugs pendientes con impacto conocido.

Evidencia necesaria para comprender incertidumbres.

Material complementario justificado.

No se limitará el contenido por un número arbitrario de tokens cuando ello implique eliminar una restricción crítica.

Si el contexto requerido supera el presupuesto previsto, se deberán separar referencias, resúmenes y documentos de consulta detallada.

La recuperación de conocimiento obligatorio tiene prioridad sobre el ahorro de tokens.

10. Eficiencia y medición

10.1. Línea base

T0 deberá producir una línea base reproducible utilizando tareas históricas representativas.

Se medirán:

Tokens estimados del paquete inicial.

Cantidad de documentos recuperados.

Cantidad de relaciones examinadas.

Cobertura de decisiones obligatorias.

Referencias irrelevantes incorporadas.

Contradicciones correctamente señaladas.

Tiempo de ejecución de las consultas.

Los resultados deberán diferenciar las mediciones automáticas de las evaluaciones humanas.

10.2. Calidad de recuperación

Para las tareas de prueba se preparará un conjunto de referencias esperadas.

El mecanismo deberá informar:

Recall: proporción de referencias relevantes recuperadas.

Precision: proporción de referencias recuperadas que efectivamente son relevantes.

Omisiones críticas: contratos obligatorios que no fueron recuperados.

Errores de vigencia: disposiciones históricas presentadas como actuales.

Errores de procedencia: relaciones sin soporte documental correcto.

Los casos de aceptación deberán tener expectativas documentadas y aprobadas independientemente de la recuperación que se evalúa.

No se permitirá utilizar exclusivamente como referencia correcta la respuesta generada por el mismo agente.

10.3. Objetivo de eficiencia

El objetivo inicial no será alcanzar una reducción porcentual predeterminada de tokens.

T0 deberá demostrar que puede recuperar el conocimiento necesario sin requerir una carga indiscriminada de documentación.

Las mejoras de eficiencia deberán medirse contra una línea base real.

La reducción de tokens nunca justificará omisiones de conocimiento crítico.

11. Integración futura con el ciclo de desarrollo

T0 debe dejar preparado el modelo, pero no activar todavía la actualización incremental.

El flujo previsto es:

El arquitecto consulta el conocimiento existente.

Se prepara y aprueba una nueva Spec.

El desarrollador ejecuta sus rondas.

Se verifican los criterios de aceptación.

La Spec se cierra y aprueba funcionalmente.

Codex realiza su auditoría de bugs conforme al proceso existente.

El agente de conocimiento incorpora los nuevos elementos y relaciones.

Se ejecutan las validaciones de metadata.

Se publica una nueva revisión del conocimiento.

La siguiente Spec utiliza la versión validada.

La integración deberá considerar que la auditoría de Codex y la actualización de conocimiento pueden producir información complementaria.

El momento exacto de captura de los bugs dependerá del orden real de cierre y auditoría del proyecto. T0 deberá documentar esa dependencia para su resolución en T1.

11.1. Actualización transaccional futura

Cada actualización deberá asociarse a un commit o rango de cambios verificable.

Los cambios se prepararán en una revisión provisional.

La revisión publicada anteriormente continuará disponible si la nueva falla sus validaciones.

No podrán publicarse actualizaciones parciales que dejen referencias rotas o estados contradictorios sin declarar.

11.2. Separación de autoridad

El agente de conocimiento podrá:

Registrar entidades.

Proponer relaciones.

Actualizar índices.

Identificar impactos.

Detectar inconsistencias.

Generar informes.

No podrá:

Aprobar decisiones.

Modificar contratos.

Cerrar bugs.

Alterar criterios de aceptación.

Declarar correcta una implementación.

Resolver unilateralmente contradicciones arquitectónicas.

12. Implementación técnica

12.1. Ubicación

Se propone crear un espacio independiente dentro del repositorio, por ejemplo:

knowledge/
  README.md
  schema/
  records/
  relations/
  indexes/
  validation/
  tests/
  reports/

La estructura final deberá adaptarse a la organización existente y evitar duplicar herramientas ya disponibles.

12.2. Diseño de procesamiento

Se recomienda una arquitectura sencilla:

Fuentes del repositorio
         |
         v
Inventario determinista
         |
         v
Extracción estructurada
         |
         v
Análisis semántico asistido por IA
         |
         v
Candidatos y conflictos
         |
         v
Validación y aprobación
         |
         v
Metadata versionada
         |
         v
Consultas y paquetes de contexto

El análisis semántico deberá utilizar salidas estructuradas y validables.

Los registros aprobados deben poder consultarse posteriormente sin volver a ejecutar el modelo de IA.

12.3. Idempotencia

Dos ejecuciones sobre el mismo estado y con las mismas entradas aceptadas no deben producir modificaciones semánticas inesperadas.

Los archivos generados deberán mantener un orden estable.

Las fechas de ejecución, estadísticas y datos volátiles se almacenarán separadamente para evitar diferencias artificiales.

La estabilidad exigida corresponde al conjunto publicado y validado, no a las propuestas semánticas iniciales del modelo, que pueden variar entre ejecuciones.

12.4. Seguridad de cambios

El agente trabajará inicialmente en archivos nuevos y no destructivos.

No modificará documentación normativa existente.

Los commits deberán tener alcance explícito y conservar la posibilidad de revertir la metadata sin afectar el código del sistema operativo.

13. Plan de ejecución de T0

T0 se dividirá en rondas independientes.

R0 — Reconocimiento

Objetivo: descubrir la estructura documental real.

Entregables:

Inventario de fuentes.

Clasificación inicial.

Identificación de esquemas existentes.

Riesgos y limitaciones.

Propuesta confirmada de ubicación y organización.

Puerta de aprobación: no se inicia la reconstrucción masiva sin validar el inventario y el esquema propuesto.

R1 — Esquema y validadores

Objetivo: implementar el contrato estructural de metadata.

Entregables:

Esquemas versionados.

Enumeraciones.

Reglas de identidad.

Validadores.

Pruebas sintéticas de relaciones, vigencia e inconsistencias.

Criterio: los casos sintéticos aprobados deben pasar y los inválidos deben rechazarse correctamente.

R2 — Extracción determinista

Objetivo: recuperar referencias y entidades explícitas sin interpretación semántica.

Entregables:

Inventario estructurado.

Identificadores.

Referencias.

Relaciones explícitas.

Informe de cobertura.

Referencias no resueltas.

Criterio: cobertura completa del inventario incluido y trazabilidad verificable de lo extraído.

R3 — Reconstrucción semántica

Objetivo: identificar conceptos, equivalencias, dependencias y cambios de vigencia.

Entregables:

Conceptos canónicos.

Relaciones propuestas.

Cadenas de evolución de decisiones.

Contradicciones.

Lista de inferencias pendientes.

Informe de incertidumbre.

Criterio: ninguna inferencia de alto impacto se publica como normativa sin validación.

R4 — Auditoría de reconstrucción

Objetivo: comprobar que el conocimiento obtenido refleja fielmente las fuentes.

Entregables:

Pruebas sobre casos históricos.

Comparación contra referencias aprobadas.

Informe de falsos positivos y omisiones.

Correcciones de metadata justificadas.

Relación de cuestiones pendientes para el arquitecto.

Criterio: no existen errores conocidos de vigencia, procedencia o identidad en los casos críticos aceptados.

R5 — Consultas y contexto

Objetivo: demostrar que el conocimiento estructurado puede recuperarse eficientemente.

Entregables:

Consultas por entidad.

Consultas de dependencias y vigencia.

Consulta de impacto.

Generador preliminar de paquetes de preparación de Specs.

Mediciones de cobertura y consumo de contexto.

Criterio: las consultas recuperan las dependencias esperadas y señalan explícitamente las incertidumbres.

R6 — Cierre de T0

Objetivo: establecer la línea base aprobada.

Entregables:

Metadata validada.

Herramientas y esquemas.

Informe de cobertura.

Informe de excepciones.

Resultados de las pruebas.

Guía de uso para el arquitecto.

Propuesta de integración incremental T1.

Commit y manifiesto de línea base.

Criterio: aprobación explícita del arquitecto.

14. Criterios de aceptación global

T0 solamente podrá considerarse completado cuando se cumplan las condiciones siguientes.

CA-01 — Integridad del inventario

Todos los archivos identificados dentro del alcance deberán estar clasificados como procesados, excluidos justificadamente o pendientes declarados.

CA-02 — Identidad

No podrán existir identificadores duplicados no resueltos entre entidades publicadas.

CA-03 — Integridad referencial

El 100 % de las relaciones publicadas deberá tener extremos resolubles.

Las referencias rotas detectadas permanecerán en el informe de excepciones, no en el grafo publicado como relaciones válidas.

CA-04 — Trazabilidad normativa

El 100 % de las relaciones normativas confirmadas deberá contar con evidencia documental verificable.

CA-05 — Separación de inferencias

Ninguna relación inferida y no aprobada podrá aparecer como contrato vigente.

CA-06 — Vigencia

Los casos críticos de prueba deberán recuperar las disposiciones vigentes sin sustituir erróneamente contratos completos mediante modificaciones parciales.

CA-07 — Incertidumbre

Toda contradicción o ambigüedad conocida que afecte un contrato crítico deberá aparecer en el informe correspondiente.

CA-08 — No alteración

T0 no podrá cambiar código funcional, decisiones aprobadas ni Specs históricas.

CA-09 — Regresión

La batería automatizada de pruebas de metadata deberá aprobarse completamente.

CA-10 — Reproducibilidad

Una reconstrucción de los índices deterministas a partir de la misma línea base y entradas aprobadas deberá producir resultados equivalentes.

CA-11 — Recuperación

Los casos de consulta aprobados deberán recuperar todas sus referencias críticas esperadas.

No se admitirá ninguna omisión crítica conocida en esos casos.

CA-12 — Medición

Deberá entregarse una línea base verificable de calidad de recuperación y consumo de contexto.

No será obligatorio demostrar todavía una reducción porcentual específica.

CA-13 — Usabilidad del arquitecto

El arquitecto deberá poder consultar decisiones vigentes, dependencias y riesgos de una nueva Spec utilizando un procedimiento documentado.

CA-14 — Publicación controlada

La metadata aceptada deberá quedar versionada y asociada al estado exacto del repositorio utilizado.

Los pendientes deberán permanecer registrados y no podrán ocultarse mediante resúmenes.

15. Condiciones de detención

El agente deberá detener la etapa afectada y solicitar una decisión cuando encuentre:

Dos contratos aparentemente vigentes que se contradicen sin regla de precedencia aplicable.

Una modificación histórica cuyo alcance no puede determinarse y afecta un contrato crítico.

Varias entidades que podrían compartir identidad pero cuya fusión tendría consecuencias normativas.

Una fuente de autoridad indispensable que no puede consultarse.

Una necesidad de modificar decisiones o especificaciones existentes.

Una inconsistencia estructural que impida publicar metadata confiable.

Una propuesta de ampliación tecnológica fuera del alcance aprobado.

La detención deberá incluir:

Descripción precisa del problema.

Referencias a las fuentes involucradas.

Alcance del impacto.

Alternativas consideradas.

Recomendación fundamentada.

Trabajo que puede continuar sin depender de la resolución.

Las incertidumbres locales no deberán detener innecesariamente actividades independientes.

16. Entregables finales

Al finalizar T0 se deberá entregar:

E1 — Inventario de conocimiento. Fuentes descubiertas, clasificación, cobertura y exclusiones.

E2 — Esquema versionado. Contratos de entidades, relaciones, estados y procedencia.

E3 — Metadata inicial. Conceptos, decisiones, reglas, Specs, relaciones y referencias reconstruidas.

E4 — Grafo consultable. Representación estructurada de las dependencias y modificaciones.

E5 — Validadores y pruebas. Herramientas deterministas y casos de regresión.

E6 — Informe de anomalías. Contradicciones, referencias inválidas, ambigüedades e inferencias pendientes.

E7 — Herramienta de consulta. Interfaz mínima que permita recuperar información y preparar contexto.

E8 — Línea base de calidad. Mediciones de recuperación, procedencia, vigencia y tokens.

E9 — Guía para el arquitecto. Procedimiento concreto para utilizar la herramienta al comenzar una nueva Spec.

E10 — Propuesta T1. Diseño de actualización incremental después de cada Spec cerrada y aprobada, sin implementación obligatoria en T0.

17. Definición de éxito

T0 habrá tenido éxito cuando sea posible formular una pregunta como:

«¿Qué decisiones, contratos, reglas, dependencias, evidencias y bugs debo considerar antes de especificar una nueva funcionalidad relacionada con la segmentación x86 y las interfaces VIO/KBD?»

Y obtener un conjunto de referencias que sea:

Correcto según la evidencia disponible.

Suficientemente completo para la tarea.

Actualizado respecto a las decisiones aprobadas.

Libre de contradicciones no declaradas.

Trazable hasta sus fuentes originales.

Reproducible.

Eficiente en consumo de contexto.

El resultado no necesita contener todo el conocimiento del proyecto. Debe permitir recuperar exactamente la información que corresponde a la tarea.

18. Restricción final

T0 no es un proyecto de documentación ni una implementación de RAG. Es la construcción de un mecanismo de integridad y recuperación del conocimiento para el desarrollo de os2sel4 mediante agentes de IA.

La complejidad incorporada deberá justificarse por su contribución verificable a la calidad, consistencia, continuidad o eficiencia del trabajo.

La aprobación de T0 no autoriza automáticamente su incorporación al proceso obligatorio de desarrollo. Esa integración será objeto de T1.

El conocimiento completo permanece en el repositorio. La metadata permite encontrarlo. Las decisiones aprobadas mantienen la autoridad. El arquitecto dirige su utilización.

FIN DE ESPECIFICACIÓN T0 — Versión 1.0, propuesta para aprobación.