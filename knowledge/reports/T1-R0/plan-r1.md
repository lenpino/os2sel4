# T1-R0 · Plan de R1 y pruebas sintéticas

R1 comienza tras la aprobación arquitectónica de R0. Su entrega es un delta reproducible con evidencia literal y dependencias localizadas. Los estados de vigencia, cobertura y auditoría que requieran integración se prueban en R2. La publicación se prueba en R3.

## Trabajo de R1

1. Resolver desde Git una base aceptada y los documentos de versión, aprobación y cierre. Comprobar condiciones, alcance, relación de commits y procedencia con los auxiliares de T0.
2. Usar un repositorio sintético para probar historias lineales y divergentes, rutas renombradas y cierres con más de un commit. Fijar extremos exactos y producir el inventario determinista de cambios.
3. Aplicar lectores T0 a fuentes del delta y conservar identificadores, citas, ruta original y actual, texto literal y revisiones. Separar declaraciones de inferencias y registrar lo que no tiene lector.
4. Clasificar por alcance y registrar cambios pendientes. Localizar las dependencias por identificador y cobertura, recuperar su fuente y documentar las faltantes. Señalar los casos para revisión de R2.
5. Verificar repetición byte a byte en sesiones independientes. Entregar extractor, delta, pruebas de identificación, informe de cobertura e instrucciones reproducibles. Presentar la evidencia a la puerta arquitectónica.

## Casos sintéticos

Cada caso negativo comprueba código o diagnóstico identificable y, desde R3, igualdad de la publicación visible antes y después del rechazo. Los casos de Git usan repositorios temporales. Los casos de consulta comparan salidas canónicas y condiciones explícitas.

| Caso de T1 §13.2 | Ronda | Entrada y resultado esperado |
| --- | --- | --- |
| 1. Spec sin aprobación | R1 | Historial con propuesta y un mensaje de cierre. Rechazar sin fuente de aprobación. Una aprobación condicionada sin evidencia de cumplimiento y un cierre de ronda para una Spec completa también se rechazan. |
| 2. Commit inexistente | R1 | OID de 40 caracteres ausente o de tipo blob. Rechazar ambos. |
| 3. Rango incorrecto | R1 | Predecesora de otra línea o extremo inicial distinto de su corte. Rechazar. Aceptar un acta posterior que acredita el mismo cierre y es alcanzable desde el corte de fuentes. |
| 4. Actualización repetida | R3 | Reejecutar mismo cierre, lote y base. Obtener la publicación ya aceptada, con una sola revisión en el historial. Repetir con una revisión vigente posterior. |
| 5. Entidad duplicada | R2 | Dos objetos con el mismo ID. Rechazar por identidad y conservar las referencias de la base. |
| 6. Cambio parcial mal aplicado | R2 | Una nueva redacción reemplaza solo un ámbito de una disposición tipo D-278. Rechazar si cambia otro ámbito. |
| 7. Disposición histórica omitida | R2 | El candidato elimina una revisión sustituida o su enlace. Rechazar y recuperar redacción y procedencia de ambas revisiones. |
| 8. Fuente crítica ausente | R1/R2 | Dependencia primaria irrecuperable. R1 registra fuente y ámbito. R2 conserva la vigencia anterior y deja expediente consultable. |
| 9. Evidencia de otro bug | R2 | Verificación atribuida a BUG-008 usada para cerrar BUG-001. Rechazar; aceptar la cadena de BUG-008 cuando sus propias fuentes la acreditan. |
| 10. Auditoría pendiente | R2 | Falta informe. Conservar estado pendiente, alcance y motivo, sin promover bugs. Un seguimiento acreditado actualiza solo los actos cubiertos y conserva avance ordinario. |
| 11. Referencia sin procedencia | R1/R2 | Localizador incompleto, cita ambigua o blob ajeno al corte. Rechazar el dato acreditado. |
| 12. Inferencia publicada como aprobada | R2 | Relación inferida sin acto humano. Mantener como candidata o rechazar su promoción. |
| 13. Conflicto entre revisiones | R2 | Dos sucesoras incompatibles para el mismo ámbito. Conservar expediente, citas y estado disputado cuando corresponda. |
| 14. Publicación concurrente | R3 | Dos lotes validados sobre la misma base. Solo uno gana la comparación atómica. El otro exige reconciliación y nueva aprobación. |
| 15. Error de publicación | R3 | Inyectar fallo antes del cambio visible y pérdida de respuesta después. El primero conserva la base. El segundo se resuelve consultando el historial y evitando un duplicado. |
| 16. Recuperación | R3 | Recuperar después de fallo con sesión limpia. Verificar hashes de la última válida. Ensayar recuperación autorizada con identidad nueva, trazabilidad y rechazo si cambió el puntero. Un candidato preparado sobre la identidad del contenido restaurado debe seguir obsoleto. |
| 17. Regresión de consultas | R2/R3 | Comparar las seis operaciones de T0, incluyendo A8.2/D-278 y BUG-001/BUG-008. Después de publicar, observar solo cambios acreditados. |
| 18. Pérdida de precondiciones | R2 | Quitar igual prioridad, último escritor bajo cerrojo o regla LDTD. Rechazar por pérdida de alcance acreditado. |
| 19. Promoción indebida | R2 | Dependencia inventariada o extraída pasa a validación semántica de toda la decisión. Rechazar. Aceptar únicamente la disposición y ámbito autorizados. |
| 20. Cambios fuera de alcance | R1/R2 | El rango incluye otra Spec y un renombre ambiguo. Registrar por separado, conservar el pendiente y rechazar incorporación silenciosa. |

Los casos de manifiesto incluyen versión incompatible, campos obligatorios ausentes, auditoría pendiente con informe, seguimiento sin autorización, hashes alterados y rutas no normalizadas. La reproducibilidad conserva los bytes del candidato y de cada artefacto determinista, con mediciones fuera de esas salidas.

### Escenarios positivos y contrapruebas de recuperación

- **R1.** Una aprobación condicionada con citas de cumplimiento y un acta definitiva posterior al corte técnico produce un delta estable. La salida conserva ambas revisiones, la identidad de un documento renombrado y un cambio ajeno separado. Repetir desde una copia recuperable produce los mismos bytes.
- **R2.** Un cambio parcial conserva la disposición anterior y sus ámbitos supervivientes. La consulta mantiene precondiciones y excepciones. Un seguimiento posterior registra la verificación del bug acreditado, preserva los demás estados y conserva el corte de avance.
- **R3.** Publicar A y luego B. Una recuperación autorizada crea C con predecesora B y contenido restaurado de A. Comparar las consultas de C con A, comprobar igualdad semántica y verificar que la procedencia distingue ambas identidades y conserva B.
- **R3.** Después de publicar C, intentar publicar un candidato cuya base esperada es A. Debe rechazarse aunque el contenido visible coincida. Repetir con autorización de recuperación ausente, contenido de A alterado y cambio concurrente del puntero. En cada caso, la operación rechazada deja intacta la identidad vigente.
