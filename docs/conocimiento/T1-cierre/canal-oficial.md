# T1 · Propuesta de acreditación del canal oficial

Propuesta histórica. La decisión posterior de operación local autoriza el publicador en Git local y reserva al propietario la sincronización manual con Bitbucket. [Guía operativa vigente](operacion.md)

**Estado.** Diseño para decisión arquitectónica. La referencia oficial, el repositorio designado y los permisos efectivos están pendientes de acreditación. `bitbucket` es el nombre del remoto configurado en el clon de trabajo. Ese dato identifica una configuración local. La publicación oficial vigente sigue siendo T0. [Expediente de cierre](expediente.md)

## Diseño propuesto

Designar un único repositorio Git compartido en un entorno existente, preferiblemente bare y con escritura local controlada por el operador de publicación. Todas las sesiones de publicación y recuperación ejecutarán el publicador aprobado con `--repo` sobre ese repositorio y su misma base de objetos y referencias. El canal ordinario usa la referencia directa `refs/knowledge/current`. Su estado inicial ausente debe corresponder al T0 conocido.

La activación mantiene la comparación que R3 ya aplica con `git update-ref --no-deref`, OID esperado y repositorio común. Git recibe el commit completo después de validar fuentes, huellas, manifiesto y aprobación. La primera transición compara con la ausencia de referencia. Una recuperación crea un commit nuevo que conserva como predecesora la publicación retirada y como origen de contenido la publicación restaurada. Los lectores fijan un OID por operación y verifican sus artefactos de forma consistente. Las referencias de ensayo pertenecen a laboratorios aislados. [Contrato R0](../../../knowledge/reports/T1-R0/contrato.md#publicación-y-recuperación) · [Mecanismo R3](../../../knowledge/reports/T1-R3/resultado.md) · [Ensayo R4](../T1-R4/continuacion.md)

Si el entorno designado se accede por transporte, la prueba debe acreditar cómo se ejecuta esa comparación del lado autoritativo, cómo se hace el control de escritores y cuándo los objetos quedan disponibles para los lectores. Un repositorio remoto que solo recibe copias o un clon de trabajo con su referencia local propia carece de esa evidencia. El uso de Bitbucket como canal autoritativo requiere demostrar las mismas garantías en el servicio configurado. Si el servicio carece de una vía verificable para el publicador aprobado, volver a la opción de repositorio compartido local o presentar una alternativa a arquitectura.

## Autoridad y acceso a acreditar

| Función | Evidencia que debe quedar en el expediente |
| --- | --- |
| Arquitecto | Identidad y delegaciones vigentes. Fuente versionada de la aprobación de cada operación, ligada a la base y al candidato o destino exactos. La selección confiable del acto por el operador forma parte del contrato. |
| Operador de publicación | Identidad con escritura efectiva en el repositorio autoritativo. Procedimiento ejecutado bajo control del operador. Registro de cada transición, rechazo y recuperación. |
| Lectores y agentes que preparan lotes | Acceso de lectura a la publicación y objetos vinculados a sus fuentes. Una preparación ordinaria se puede ejecutar con objetos de solo lectura. |
| Administrador del repositorio | Inventario de permisos, credenciales de servicio y vías administrativas con escritura. Control de cambios de permisos y registro de accesos excepcionales. |

Acreditar permisos efectivos para los sistemas de archivos, servicios o capas de acceso que formen el canal. Verificar exclusión de escritores ajenos aunque puedan actualizar otras ramas. El operador con acceso de escritura al repositorio constituye un actor confiable del procedimiento. Su acceso administrativo directo debe quedar controlado y auditado. Si se exige impedir técnicamente que ese operador omita el publicador, demostrar que el entorno existente permite esa restricción antes de proponer el canal. La firma o autoría Git solo se puede presentar como prueba de identidad si el entorno verifica esa identidad con un mecanismo acreditado.

## Pruebas propuestas en un entorno homólogo

Las pruebas de escritura y de fallo requieren autorización propia y un repositorio de calificación separado de la referencia oficial. Usar el mismo tipo de despliegue, almacenamiento, Git, backend de referencias, límites de acceso y ruta de publicación que se proponen para el canal. El control de permisos debe usar las identidades y permisos de ensayo equivalentes. Conservar los OID, salidas, errores y versiones en un acta de evidencia.

| Comprobación | Evidencia de aceptación |
| --- | --- |
| Identidad y base de arranque | Dos sesiones identifican el mismo directorio Git autoritativo y la misma referencia. La lectura inicial comprueba T0 y sus huellas. Un lector nuevo recupera los objetos requeridos. |
| Escritores y lectores | El operador autorizado puede publicar por el procedimiento aprobado. Una identidad de lectura y una identidad ajena no pueden escribir la referencia. Ejercitar además escrituras directas disponibles por transporte, filesystem o administración delegada, según el entorno. |
| Aprobación y base | Candidato válido sin acto, acto para otro hash o base y candidato basado en una identidad anterior son rechazados. La identidad visible conserva su valor previo a cada contraprueba. |
| Concurrencia real | Dos procesos sincronizados compiten sobre el mismo OID esperado. Solo uno activa el cambio. Un reintento idéntico devuelve la identidad ya aceptada y un candidato diferente queda obsoleto. Ejercitar también la creación inicial desde una referencia ausente. |
| Interrupción y recuperación | Interrumpir antes del cambio de referencia y después del cambio con resultado desconocido. Comprobar qué quedó visible, reintentar con seguridad y recuperar un contenido anterior con identidad nueva. Comprobar el rechazo de candidatos sobre la identidad anterior. |
| Coherencia y visibilidad | Un lector que fija la revisión anterior durante el cambio termina con sus propios artefactos. Un lector posterior verifica todos los objetos de la revisión nueva. Una referencia inválida o un objeto faltante devuelve error. |
| Disponibilidad y archivo | Una copia independiente recupera la cadena, manifiestos y fuentes de aprobación y pasa `git fsck --connectivity-only`. Comprobar la conservación de objetos alcanzables conforme a la política de archivo. |
| Separación de ensayo | La vía ordinaria rechaza una revisión marcada como retrospectiva. Los permisos y referencias del ensayo quedan separados del canal propuesto. |

Si se admiten espejos de lectura, conservar la identidad que verificó cada uno y acreditar cómo se actualizan las referencias y sus objetos. Una lectura anunciada como vigente requiere el estado autoritativo verificado para esa operación. Un espejo rezagado puede servir como lectura histórica fijada a su propia identidad.

## Acta y secuencia de habilitación

1. **Selección.** Registrar el OID de herramientas `a8ce24e699649e94f9c39c3070c22a3f26e22d91`, repositorio propuesto, entorno homólogo, versión y backend Git, referencia, permisos efectivos, operador autorizado, retención de objetos y procedimiento de recuperación.
2. **Calificación.** Registrar por control la versión ensayada, las identidades, OID previo y posterior, evidencias y fallos abiertos. Verificar que los casos de aceptación preservan la publicación completa, los permisos y la historia. Una garantía ausente impide presentar el canal como acreditado.
3. **Habilitación.** Obtener una decisión expresa que identifique repositorio, referencia, operador y condiciones acreditadas. La habilitación del canal no implica la aprobación de un candidato de conocimiento.
4. **Primera publicación.** Solicitar la autorización de una operación concreta, con la predecesora oficial, la Spec ordinaria y la huella exacta. Hasta entonces la base oficial sigue en T0.

El acta de acreditación tendrá que resolver la autoridad efectiva sobre el repositorio compartido y la visibilidad para lectores y conservará por escrito cualquier límite del servicio. Las fallas físicas de almacenamiento, las intervenciones administrativas sobre la referencia y la custodia de credenciales son riesgos operativos que el ensayo aislado de R3–R4 dejó fuera de su alcance. La [guía operativa](operacion.md) describe cómo detectar resultados inciertos y restaurar contenido bajo una identidad nueva.
