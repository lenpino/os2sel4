# Revisión incremental de bugs

Primera pasada: 7 de noviembre de 2026, sobre el commit
`560c8f7634f8c3a9722bd25b7bee148f08e5d2a7`.

Se confirmaron tres hallazgos mediante cuatro ejecuciones: dos errores de
manejo de estado y una carrera en un contador diagnóstico. No se modificó
código de producción. Esta revisión no evalúa la arquitectura.

## Revisiones posteriores

- [H10, 28 de diciembre de 2026](h10-2026-12-28.md) registra BUG-025 a BUG-027, con tres hallazgos reproducidos en host.

- [H9c, 15 de diciembre de 2026](h9c-2026-12-15.md) registra BUG-021 a BUG-024, con cuatro hallazgos reproducidos en host.

- [H9a y H9b, 13 de diciembre de 2026](h9a-h9b-2026-12-13.md) registra BUG-017 a BUG-020, con cuatro reproducciones en host.

- [H8, 10 de diciembre de 2026](h8-2026-12-10.md) registra BUG-015 en la validación de h8i y BUG-016 en la consulta del estado del teclado PS/2.

- [H7 y H7b, 10 de diciembre de 2026](h7-h7b-2026-12-10.md) registra BUG-013 y BUG-014, ambos P2 y reproducidos en host.

- [H6, 23 de noviembre de 2026](h6-2026-11-23.md) recoge BUG-009 a BUG-012 en consola y núcleo de texto, abiertos por inspección y cerrados el mismo día, antes de H7, con una prueba dirigida cada uno.

- [Cierre de BUG-008, 13 de noviembre de 2026](cierre-bug008-2026-11-13.md):
  corregido en `9c48bfc`; pasan la reproducción original y la suite de `objects`.
- [S12, 12 de noviembre de 2026](s12-2026-11-12.md): BUG-008, P2,
  confirmado al rechazar una apertura después de cerrar todos los handles.
  La suite existente pasa y el reproducible dirigido falla.
- [Verificación de cierre de S11, 10 de noviembre de 2026](cierre-s11-2026-11-10.md):
  BUG-004 a BUG-007 cerrados, con reproducciones originales en verde sobre
  `5fd1297`. No se encontraron hallazgos nuevos en el diff de corrección.
- [S11, 10 de noviembre de 2026](s11-2026-11-10.md): diff hasta `31b572c`;
  BUG-004 a BUG-007, cuatro hallazgos nuevos con reproducciones. La carrera
  de ranura de BUG-004 tiene prioridad P1. Los otros tres tienen prioridad P2;
  BUG-007 depende de usar menos ranuras que las 16 de la configuración actual.

## Índice por componente

La pasada de H10 cubre el [intérprete H10SH](componentes/interprete-h10.md) y la
[validación de H10e](componentes/validacion-h10e.md). El informe recoge la
cobertura de carga, rutas, consola y señales.

La pasada de H9c cubre la [escritura FAT16 y la propagación de errores](componentes/escritura-h9c.md),
el [comprobador de consistencia](componentes/comprobador-h9c.md) y la
[validación de manifiestos](componentes/manifiesto-h9c.md).

La pasada de H9a y H9b cubre [ATA PIO](componentes/ata-h9a.md),
la [validación de los arranques de H9a](componentes/validacion-h9a.md),
el [montaje FAT16](componentes/fat16-h9b.md) y el
[contraste de manifiestos de H9b](componentes/manifiesto-h9b.md).

La tabla siguiente conserva la cobertura de la primera pasada. La cobertura
y los resultados de S11 están en su informe enlazado arriba. La cobertura
de H7 y H7b se recoge en su informe y en las fichas de
[herencia de handles](componentes/objects-h7.md) y
[terminación por excepción](componentes/doscalls-h7b.md). La pasada de H8
cubre [consola y PS/2](componentes/consola-h8.md) y
[validación de h8i](componentes/h8i.md).

| Componente | Estado de esta pasada | Hallazgos | Evidencia |
| --- | --- | --- | --- |
| Carga y ciclo de vida OS/2, `lib/os2exec` | Se reprodujo la terminación fallida | BUG-001, P2 | [Ficha](componentes/os2exec.md) |
| Handles y referencias, `servers/objects`, `lib/objref` | Se reprodujeron cierre y salida fallidos | BUG-002, P2 | [Ficha](componentes/objects.md) |
| Caché de rutas, `lib/objclient` | Se ejecutó una prueba concurrente con ThreadSanitizer | BUG-003, P3 | [Ficha](componentes/objclient.md) |
| Memoria, `servers/memory`, `lib/os2mem`, `lib/guestmem`, `lib/epoch` | Lectura inicial y suite existente | Sin hallazgo confirmado en esta pasada | `out/review-baseline.log` |
| Procesos nativos, `servers/proc` | Lectura de la máquina de estados y suite existente | Sin hallazgo confirmado en esta pasada | `out/review-baseline.log` |
| Tiempo y mutex, `servers/time`, `lib/clock`, `lib/os2tick`, `lib/os2sem`, `lib/os2term` | Lectura inicial y suite existente | Sin hallazgo confirmado en esta pasada | `out/review-baseline.log` |
| Parser de ejecutables, `lib/lx` | Lectura parcial y suite existente | Pendiente de revisión dirigida completa | `out/review-baseline.log` |
| Monitor | Lectura parcial y suite existente | Pendiente de revisión dirigida completa | `out/review-baseline.log` |
| Root task y arranque | Lectura parcial de ELF, CPIO, servicios y runtime | Pendiente de pruebas dirigidas | Sin reproducción nueva |
| Transporte y bucle de servicios | Lectura inicial y suite existente del banco de respuestas | Pendiente de entradas malformadas y concurrencia del transporte | `out/review-baseline.log` |
| Generador de stubs y validación IDL | Lectura parcial y suite existente | Pendiente de revisión dirigida completa | `out/review-baseline.log` |
| DLL del invitado, consola y scripts | Exploración inicial | Pendiente de revisión dirigida completa | Sin reproducción nueva |

P2 indica un fallo funcional que requiere un error previo del servicio.
P3 indica un problema de menor impacto, limitado aquí al contador diagnóstico.
«Sin hallazgo confirmado» no significa que el componente esté libre de bugs.
El código de terceros en `kernel/` no se auditó.

## Verificación

`scripts/test-host.sh` terminó con código 0 dentro de `os2sel4-build`.
Pasaron los dos grupos de 258 pruebas Python, las suites C, los controles
de autonomía y las pruebas de épocas con ThreadSanitizer. Log completo:
`out/review-baseline.log`.

Se añadieron pruebas dirigidas en [test/review](../../test/review/README.md).
Usan la implementación real del componente y simulan los servicios externos.
Los resultados finales están en `out/review/results.json` y los logs individuales.
`out/` está ignorado por Git; las fichas conservan los resultados observados
y las fuentes versionables permiten regenerarlos.

| Reproducción | Resultado observado |
| --- | --- |
| `exec_terminate` | Aserción fallida, SIGABRT, código Python -6 |
| `objects_close` | Aserción fallida, SIGABRT, código Python -6 |
| `objects_exit` | Aserción fallida, SIGABRT, código Python -6 |
| `objclient_race` | ThreadSanitizer detectó una carrera, código 66 |

Las pruebas nuevas expresan el comportamiento correcto y fallan con el código
actual. El ejecutor devuelve 1 si alguna falla. No se incorporaron a la suite
normal para mantener separadas la revisión y las correcciones futuras.
No se ejecutaron imágenes completas en QEMU ni VMware Fusion.

## Cómo continuar

Desde el 7 de noviembre de 2026, las revisiones siguientes se centran en los
diffs del proyecto, buscando bugs introducidos por los cambios. Se conserva
esta primera pasada como antecedente, sin convertirla en una revisión de
arquitectura.

Al terminar cada revisión de bugs, guardar un informe fechado en este directorio,
enlazarlo en «Revisiones posteriores» y añadir o actualizar la ficha de cada
componente con hallazgos. Registrar las pruebas ejecutadas y distinguir los
hallazgos por inspección de los reproducidos. Enlazar el informe al responder.

Cada ficha mantiene por separado ubicación, contrato local, reproducción,
observación e impacto. Para añadir una pasada, conservar los IDs existentes,
registrar el commit revisado y actualizar la cobertura del índice. Para cerrar
un hallazgo, registrar la corrección y volver a ejecutar su prueba dirigida y
la suite del componente.

### Coordinación con otros agentes

- El agente de revisión confirma sus archivos con pathspecs limitados a
  `docs/revision-bugs/` y `test/review/`. Antes del commit verifica que el diff
  corresponda a su trabajo y no incluye cambios de otros agentes.
- Las operaciones que modifican el índice se ejecutan secuencialmente. Si Git
  informa que existe `index.lock`, el agente espera y reintenta; nunca borra
  un lock que no creó. Si el conflicto persiste, lo informa al usuario.
- Cada hallazgo que coincida con una spec en curso identifica la spec y el
  requisito o fase afectados. La decisión de corregirlo dentro de esa spec
  o diferirlo queda explícitamente pendiente hasta que se resuelva.

BUG-001 coincide con **S13, fase 3**. Está pendiente decidir si se corrige
en S13 o antes de H5b; véase su [ficha](componentes/os2exec.md).

La siguiente pasada debe priorizar reutilización de memoria mientras otro hilo
mantiene un tramo de acceso abierto, fallos intermedios al crear o detener
hilos, y longitudes y punteros del código generado. Esas rutas todavía no
tienen una conclusión en este informe.
