# T1 · Informe de entrega a la puerta arquitectónica

Este informe registra el corte inicial `0b0991f`. El [informe del ensayo retrospectivo](continuacion.md) contiene la continuación autorizada y su resultado.

**Estado.** T1 tiene R0–R3 aprobadas. R4 presenta evidencia parcial y dos impedimentos para el cierre. El ensayo histórico de S12 carece de una base de conocimiento anterior admisible. La CI del corte aprobado de R3 falló por la ubicación de un ejemplo documental. T0 sigue siendo la línea base oficial. [Resultado de R4](resultado.md)

## Entregas acreditadas

| Ronda | Resultado aprobado |
| --- | --- |
| R0, `a39e9da` | Contrato operativo, estados, manifiesto, autoridad y plan de verificación. |
| R1, `b7e8c18` | Delta Git reproducible desde una base y cierre acreditados, procedencia y atribución separada. |
| R2, `b91b3d0` | Lote provisional v1, comparación de vigencia por ámbito, cobertura histórica limitada y auditoría por sujeto. El ejemplo conservó 72 ámbitos previos. |
| R3, `7ec90ff` | Activación atómica, historial recuperable, distinción de identidades, reintentos y consultas sobre un solo commit. |

[Contrato R0](../../../knowledge/reports/T1-R0/contrato.md) · [Informe R1](../../../knowledge/reports/T1-R1/resultado.md) · [Informe R2](../../../knowledge/reports/T1-R2/resultado.md) · [Procedimiento de publicación R3](../../../knowledge/reports/T1-R3/resultado.md)

## Estado de los criterios de aceptación

| Criterios | Evidencia y límites |
| --- | --- |
| CA-01, CA-02, CA-05, CA-06 y CA-15 | Los casos de R1–R3 acreditan origen, procedencia, referencias y autoridad vinculada al candidato. S12 aporta 17 citas recuperables y un cierre inequívoco. Falta la aprobación del lote histórico exacto porque aún no existe. |
| CA-03, CA-04, CA-07 y CA-08 | Las 133 regresiones pasaron. Las pruebas cubren cambios parciales y alcance de cobertura. A8.2/D-278 y BUG-001/BUG-008 siguen abiertos. Falta el contraste de vigencia S12 antes y después en un índice publicado. |
| CA-09, CA-10, CA-11, CA-12 y CA-13 | La suite prueba reintentos, fallos, recuperación y concurrencia en copias aisladas. La traza S12 se reprodujo byte a byte. Falta la repetición limpia del ciclo histórico completo. |
| CA-14 | Se midieron recuperación documental, comprobaciones Git y rechazos. El costo del ciclo completo carece de medición comparable por el bloqueo de base. |
| CA-16 y CA-18 | La entrega R4 versiona el diagnóstico y un verificador de ensayo. El alcance histórico se limita a S12 y sus dependencias necesarias. |
| CA-17 | La CI del corte aprobado de R3 conserva un fallo reproducible de `kal42`. El traslado experimental supera `kal42` en la copia aislada. La corrida diagnóstica se detuvo en VMware por una IRQ ausente en `s10n`. La repetición y las suites restantes pasaron de forma independiente. El cierre requiere una CI satisfactoria del corte que se someta a aceptación o una excepción expresa. |

## Operación disponible y condiciones para el cierre

Para preparar una Spec se conservan las seis consultas documentadas de T0 y el aviso de cobertura. Para un cierre posterior a una base admisible se dispone de la acreditación de R1, la integración provisional de R2 y la revisión del manifiesto exacto de R3. La publicación oficial requiere acreditar el repositorio designado, sus permisos y el contrato de actualización de referencias. [Guía de consulta](../../../knowledge/reports/T0-R6/guia.md) · [Procedimiento operativo R3](../../../knowledge/reports/T1-R3/resultado.md)

La decisión solicitada es autorizar el tratamiento de una base histórica de ensayo y decidir el traslado documental que permita volver a validar CI en un corte aceptable. Con esas decisiones se puede completar la traza S12, medir el ciclo en ambas vías y presentar de nuevo R4 a la puerta arquitectónica. El acta de cierre y toda publicación oficial conservan sus autorizaciones independientes.
