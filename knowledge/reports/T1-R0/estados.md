# T1-R0 · Modelo de estados

El expediente de cada intento registra estado, insumos fijados, artefactos, resultado de controles, referencias a actos humanos y diagnóstico. Una publicación aceptada es inmutable. Los estados describen intentos y dejan rastros separados de los bytes deterministas del candidato.

| Estado | Evidencia de entrada y salida |
| --- | --- |
| Preparación | Fija base, ID y versión de Spec, autoridad, alcance, cierre y cortes Git. Registra auditoría y fuentes faltantes. Un cierre insuficiente impide avanzar. |
| Extracción | Produce delta literal, clasificación de alcance y referencias históricas. Cada dependencia imprescindible queda acreditada o da origen a un expediente. |
| Revisión | Integra el candidato. Presenta cambios normativos, cobertura, excepciones, inferencias y conflictos. La evaluación humana se registra por ámbito cuando corresponde. |
| Validación | Registra resultado de verificaciones de forma, fuentes, integridad, regresión, reproducibilidad y diferencias contra la base. Un cambio de entradas o bytes invalida la validación anterior. |
| Aprobación | El arquitecto deja un acto recuperable ligado al hash del candidato y a su predecesora. El aprobado queda listo para publicación autorizada. |
| Publicación | La comparación atómica confirma la base y hace visible una revisión íntegra. Persistir el resultado comprobable leyendo la identidad vigente o su cadena. |
| Rechazo | Registra motivo, evidencia, alternativas y ámbitos que pueden continuar. Los artefactos quedan fuera de las consultas vigentes. |
| Recuperación | Recupera el expediente y verifica el estado visible. Reanuda desde el último paso acreditado o prepara otro intento. Si el candidato ya aparece en el historial aceptado, informa su identidad existente. |

Flujo ordinario de preparación a publicación según el orden de la tabla. Revisión y validación pueden repetirse con un candidato corregido. Una detención deja el último estado acreditado y el motivo. El rechazo por base obsoleta lleva a preparar de nuevo desde la vigente. La recuperación por resultado desconocido debe comprobar primero si la publicación ocurrió. El estado de auditoría es ortogonal a este ciclo.

## Checkpoint para una sesión nueva

Registrar objetivo, ID de Spec, commits y manifiesto de la base, identificador del intento, fase, pasos completados, rutas y hashes de artefactos, pendientes e incertidumbres, resultados de pruebas y próxima actividad autorizada. El checkpoint orienta la reanudación y cada fuente conserva su propia autoridad. Guardar diagnósticos y métricas fuera del manifiesto determinista.
