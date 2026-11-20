# T0-R4C · Correcciones del piloto LDT

Se solicita al arquitecto revisar las cinco correcciones de R4C y decidir el tratamiento de la reserva de CI. El lote corregido publica 107 citas, 48 registros de disposición y 23 relaciones. Conserva las 14 redacciones originales del piloto y las incertidumbres A8.2/D-278 y BUG-001/BUG-008. [Lote corregido](../../records/T0-R4C/ldt.json) · [Auditoría de partida](../T0-R4/resultado.md)

## Correcciones y regresiones

| Caso | Corrección y prueba |
| --- | --- |
| D-205 (2) | La exclusividad de la GDT se conserva como texto histórico con estado `superseded` para el ámbito afectado por D-278 (4). Se separan la ausencia de CPL 0 y el acceso desde el host, ambos vigentes. También se comprueban la política EPT, la inmutabilidad de la paginación y el permiso provisional de las tablas del hilo. Reintroducir el estado `current` para la exclusividad hace fallar la aceptación. |
| D-275 (8) | La cita enlazada de LDT2 abarca las líneas 3–58. Incluye los resultados de cuatro tiles completos y uno parcial, los indicadores de éxito de las asignaciones y de LSL, y las observaciones de atributos y bases que ya se entregaban. Reponer el recorte anterior, líneas 36–58, provoca rechazo. |
| D-278 (1) | El evaluador exige un único pasaje auténtico, enlazado a la disposición y recuperable en la captura versionada del 17b con una sola cabecera de ejecución. El mismo pasaje debe contener el indicador y resultado de LSL, el retorno exitoso de la consulta y el tamaño de DosQueryMem. Eliminar o alterar cualquiera de los dos valores, o aportar una captura de otra ejecución para completar el pasaje, provoca rechazo. |
| Retirada | El paquete incluye `ldt_escribir_tiles`, su acceso a la ventana, el cerrojo de la operación y el error sin retirada cuando los argumentos de DosExit son ilegibles. Las pruebas detectan el recorte antiguo de A8.2 y la omisión del pasaje de H6b. La discrepancia sobre los objetos retirados sigue abierta. |
| Medición | Se recupera la precondición de igual prioridad de los hilos y la revisión prevista cuando exista DosSetPriority. Una consulta que entrega los tiempos y omite esa precondición falla la aceptación. |

La partición de D-205 conserva literalmente la fila de cada revisión y usa el mismo identificador lógico para la exclusividad histórica. Las dos claves nuevas localizan obligaciones independientes. D-278 (4) cita D-205 y justifica la sustitución parcial mediante el acceso implícito de la CPU a los descriptores de la LDT. [Registro de decisiones](../../../docs/decisiones.md:382) · [D-278](../../../docs/decisiones.md:588) · [Mapa](../../pilot/ldt_map.py)

La medición de tiles se tomó de la salida LDT2 que cita D-275 (8). Para el último tile parcial, la captura registra LSL exitoso y límite 0x8FFF. Para el entorno, la captura LDTD del 17b registra LSL exitoso con 0xA36 y DosQueryMem exitoso con 0xA37. El nombre de campo `comprometido` procede de la instrumentación que imprime el tamaño devuelto por DosQueryMem. El manifiesto identifica la salida y el commit del binario. [LDT2](../../../docs/investigacion/s0/2026-11-16b/LDT2.TXT:21) · [Captura LDTD](../../../docs/investigacion/s0/2026-11-17b/LDTD.TXT:83) · [Manifiesto](../../../docs/investigacion/s0/2026-11-17b/RECOLECCION.txt) · [Instrumentación](../../../test/s0/ldt/ldt.c:241)

Las condiciones de retirada proceden del bloque de escritores de A8.2 y de H6b §4. La precondición de prioridad también está explícita en H6b §4. [A8.2](../../../docs/reglas-arquitectura.toml:193) · [H6b, argumentos de salida](../../../docs/specs/H6b.md:173) · [H6b, prioridad](../../../docs/specs/H6b.md:188)

## Validación y contraste con las fuentes

- **Verificación del implementador.** Pasaron las 56 pruebas anteriores y 6 nuevas. Las nuevas prueban los defectos descritos en la tabla mediante copias alteradas del lote. La aceptación conserva las siete consultas y comprueba 51 testigos, 24 expectativas de estado, 9 de cambio y 2 conjuntos de observaciones en su captura. La construcción vuelve a comprobar el fixture normalizado de 160 líneas. La prueba de publicación conserva la salida anterior ante datos inválidos y ante un rechazo tardío de aceptación. [Regresiones](../../tests/test_ldt.py) · [Referencia R4C](referencia.toml)
- **Contraste posterior con un método independiente del evaluador.** El comprobador ejecuta la CLI, busca los pasajes devueltos en Git, calcula límite más uno para cada tile, coteja los campos del entorno con una captura y su manifiesto, lee la tabla TOML de A8.2 y verifica los pasajes de H6b. Pasaron los cinco casos. Se usaron los hallazgos de R4 aprobados como preguntas de control. El mismo agente ejecutó ambos métodos. La revisión humana de R4C corresponde al arquitecto. [Comprobador](contraste.py)
- **Reproducción.** Una copia recuperada del corte con los archivos R4C y una semilla de hash distinta produjo los mismos bytes. El SHA-256 del lote es `8231762bcbdeaec1885cddf9278df313220dc122666322da57263b640af87aba`. La auditoría histórica R4 sigue reproduciendo su propio anexo, incluida la contraprueba que pasaba con la referencia anterior.

```sh
python3 -B knowledge/pilot/ldt.py evaluate
python3 -B knowledge/reports/T0-R4C/contraste.py
python3 -B -m unittest discover -s knowledge/tests
python3 -B knowledge/pilot/ldt.py build --output /tmp/t0-r4c-ldt.json
cmp /tmp/t0-r4c-ldt.json knowledge/records/T0-R4C/ldt.json
```

## Alternativas para la reserva de kal42

La CI original en copia aislada pasó portabilidad y se detuvo en `kal42` al leer el JSON de R2. Quedaron omitidos builds A/B, análisis y arquitectura. El caso mínimo de R4 siguió reproduciendo seis nombres históricos presentes en 28 campos. El log local de esta corrida está en `out/T0-R4C/test-host.log`. [Diagnóstico y caso mínimo](../T0-R4/resultado.md)

| Alternativa para decisión separada | Preservación y coste |
| --- | --- |
| Trasladar los artefactos de transcripción a una ubicación documental versionada | Conserva los bytes, las citas y las revisiones Git. Requiere migrar productores y consumidores y demostrar que el control sigue rechazando el identificador obsoleto en código y fuera de la ubicación documental aprobada. Es la opción recomendada por su menor cambio al contrato de datos. |
| Publicar localizadores verificables a blobs Git con recuperación literal | Conserva la ortografía al leer la fuente. Requiere un contrato de datos nuevo, migración de consumidores y acceso a la historia completa para reconstruir las citas. |
| Autorizar una excepción específica para un artefacto y corte determinados | Permite conservar la ruta y el contenido literal. Requiere una decisión que acote el artefacto y sus bytes y controles que detecten un nombre obsoleto añadido a código. Su mantenimiento aumenta con cada publicación histórica. |

La CI general y los dos expedientes abiertos siguen pendientes. Las observaciones de R4 sobre la proyección del mínimo de D-211, la clasificación de los enlaces de cumplimiento experimental y la selección de referencias complementarias quedan pendientes de decisión fuera de estas cinco correcciones. R4C queda en la puerta de aprobación. R5 requiere autorización expresa.
