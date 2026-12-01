# H7 R0: fuentes, sondas y P0

Spec H7, R0 (aprobada el 24 de noviembre de 2026; D-280 a D-287). Plan de
E7 pedido en macOS (`context_e7 plan --task-type api_contract --mcp`): no
salió degradado (`mcp_version` 1.5.0, generación
`sha256:d0770d7a…5da`), con las recetas `verify-api-contract`,
`verify-abi-layout` y `compare-runtime-behavior`. Salidas de ArcaOS 20.45:
`docs/investigacion/s0/2026-11-24/` (20 archivos; binarios y SHA-256 en
`RECOLECCION.txt`).

**Resumen.**
- P0 se cumple en el código. Dos textos todavía dicen «su pila y su bloque»
  (sección 1).
- ArcaOS contradice a IBM en seis puntos (sección 5.6). El más importante
  para H7b es que una excepción no continuable que el manejador «continúa»
  termina el proceso en lugar de entregar `XCPT_NONCONTINUABLE_EXCEPTION`.
- Para P7, el programa se ve a sí mismo con una ruta completa en mayúsculas,
  y `DosOpen` de esa ruta abre el mismo archivo. Con un EXE en ejecución,
  solo se admite la lectura con «deny write» o «deny none» (sección 6).

## 0. Decisiones del usuario (24 de noviembre de 2026)

Informo el cierre de R0; no hay nada que decidir.
1. «Mismo binario»: opción a. Los siete binarios que corrieron en ArcaOS
   quedan en `docs/investigacion/s0/2026-11-24/binarios/`, con los SHA-256
   de `RECOLECCION.txt`. La comparación con una recompilación desde el árbol
   limpio está en la sección 10.
2. P0: opción a, aplicada (sección 1).
3. Un solo commit «H7 R0».
4. La clasificación de las diferencias con IBM está en la sección 5.6.
5. P7 quedó decidido en D-288 (sección 6).

## 1. P0: retirada de la LDT al terminar un hilo

**Verificado** en el código del árbol limpio (`3175653`):

- `crear_tib` (`lib/os2exec/proceso.c:110-128`) registra la reserva de
  64 KB de los bloques TIB con `os2exec_ldt_agregar(..., 0)`: el dueño es 0,
  el proceso.
- `os2exec_crear_hilo` (`lib/os2exec/proceso.c:643`) registra solo la pila
  del hilo, con su índice de TCB como dueño. La prueba del host
  `ldt_lista` (`test/os2exec/test_arranque.c:1315-1326`) lo comprueba: el
  hilo agrega una sola entrada, de clase datos, con la pila y dueño 2.
- `ldt_publicar_lista` (`monitor/ldt.c:102-124`) guarda como objetos de un
  hilo solo las entradas con dueño distinto de 0. `ldt_retirar_hilo`
  (`monitor/ldt.c:127-138`) borra solo esos objetos y no hace nada con el
  dueño 0. El monitor la llama con `kal42_tid()`, que en un proceso es el
  índice de TCB que la root task pasó al hilo (`lib/boot/boot.c:70`): el
  mismo número que usa la personalidad como dueño.
- `os2exec_hilo_salir` (`lib/os2exec/proceso.c:787-797`) libera la pila del
  hilo, sus regiones internas (por índice de TCB) y **pone en cero** su
  bloque TIB, sin liberar la reserva. Ninguna de esas tres cosas la usa otro
  hilo (D-210, 4).

**Desacuerdo documental, no de código.** Dos textos conservan la redacción
anterior a D-278 (3):
- `docs/reglas-arquitectura.toml:192`, la fila del llamador
  `gen_monitor_ldt_exit`: «retires only the stack and the block of the
  thread». El texto de la regla (línea 181) ya está enmendado.
- `docs/specs/H6b.md:172`: «borra los descriptores de su pila y de su
  bloque».

**Aplicado (opción a).** La fila de `gen_monitor_ldt_exit` dice ahora
«retires only the objects that go with that thread (its stack; the reserve
that holds the TIB blocks of all the threads is an object of the process,
D-278 (3))». El TOML se lee sin error con `tomllib`, y
`scripts/check-arquitectura.sh` da «ok, 0 nuevos, 16 excepciones». En
`docs/specs/H6b.md:172` se agregó una nota que remite a D-278 (3); el texto
histórico no cambió.

## 2. Recorte de la lista candidata

N4 (`wtouch`, `exe2bin`) importa, de la lista, solo `DosUnwindException`
(357), hoy provisional (fila «Exportaciones de N4» de `docs/fuentes.md`).
Lo demás lo piden las sondas. Propuesta, para confirmar:

| API | Ordinal | Etapa | Sonda que la usa |
| --- | --- | --- | --- |
| `DosExecPgm` | 283 | H7 | `HIJOS`, `HERENCIA`, `PIPES` |
| `DosWaitChild` | 280 | H7 | `HIJOS`, `PIPES` |
| `DosKillProcess` | 235 | H7 | `HIJOS` |
| `DosCreatePipe` | 239 | H7 | `PIPES` |
| `DosDupHandle` | 260 | H7 | `HERENCIA`, `PIPES` |
| `DosSetFHState` | 221 | H7 | `HERENCIA`, `PIPES` |
| `DosQueryFHState` | 276 | H7 | `HERENCIA`, `PIPES` |
| `DosQueryModuleName` | 320 | H7 (agregada) | `ABREEXE` |
| `DosSetExceptionHandler` | 354 | H7b | `EXCEPCIONES` |
| `DosUnsetExceptionHandler` | 355 | H7b | `EXCEPCIONES` |
| `DosRaiseException` | 356 | H7b | `EXCEPCIONES` |
| `DosUnwindException` | 357 | H7b (hoy provisional) | `EXCEPCIONES`, N4 |

`DosQueryModuleName` no estaba en la lista candidata. La agrego porque el
punto 5 de «Lo que debe fijar R0» pide la ruta que ve el programa en
`DosQueryModuleName`.

## 3. Fuentes de IBM

Todo está en la fila «Procesos, handles, pipes y excepciones (Spec H7,
R0)» de `docs/fuentes.md`.

- **Ordinales.** Los seis nuevos (221, 239, 260, 276, 320 y 356) vienen de
  los registros IMPDEF de `os2386.lib`, con sus cuatro alias. Los seis ya
  registrados (235, 280, 283, 354, 355 y 357) coinciden. **Verificados en
  el chat** el 24 de noviembre de 2026 (D-04) con un lector independiente
  de los registros IMPDEF (COMENT 0xA0, subtipo 01) de
  `OS2DOC/os2toolkit45/lib/os2386.lib`, SHA-256 `60cb80db…f1a3`, el mismo de
  `docs/fuentes.md`: los doce nombres, con su alias en mayúsculas,
  importan de `DOSCALLS` por ordinal con los valores de la tabla. La corrida no los contradice: ArcaOS cargó las cinco sondas
  y cada llamada se comportó como la API nombrada.
- **Firmas y constantes**: de `bsedos.h`, `bsexcpt.h` y `bseerr.h` del
  Toolkit 4.5, con sus líneas.
- **Semántica**: de `cp1.inf`, por nodo. `cp1.inf` no tiene nodo
  «Remarks» para `DosCreatePipe`: el comportamiento de los pipes solo lo
  fija la sonda `PIPES` (D-285).

### Cobertura de `cp2.inf` para D-105

D-105 pide fuente de IBM para los códigos, las estructuras y el código de
terminación. **No la doy por completa.** La columna «Estado» ya incluye lo
que aportó la sonda `EXCEPCIONES`.

| Lo que D-105 necesita | Qué hay en `cp2.inf` | Estado |
| --- | --- | --- |
| Códigos `XCPT_*` | Un nodo por excepción, `toc:834` a `toc:861`; tablas en `toc:812` y `toc:833` | Cubierto |
| Estructuras | `EXCEPTIONREGISTRATIONRECORD` (`toc:181` a `toc:183`), `EXCEPTIONREPORTRECORD` (`toc:184` a `toc:190`), `CONTEXTRECORD` (`toc:32`) | Cubierto; los offsets salen de `bsexcpt.h` y la sonda los confirmó (sección 5.5) |
| Interfaz del manejador y valores de retorno | `toc:823`, `toc:824`, `toc:829` | Cubierto |
| Orden de la cadena | `toc:811` (LIFO), `toc:832` (el registro en la pila) | Cubierto y observado igual |
| Desenrollado | `toc:819`, más `DosUnwindException` en `cp1.inf` (`toc:1931`, `toc:1936`) | Cubierto y observado igual |
| No continuables | `toc:857` (corregido; ver la nota al pie de esta tabla): continuar una no continuable lanza `XCPT_NONCONTINUABLE_EXCEPTION` | **Contradicho** por ArcaOS (sección 5.6) |
| Acción por omisión | «The process is ended» en cada nodo de excepción | Cubierto y observado igual |
| Código de terminación sin manejador | `toc:514` define `TC_EXCEPTION` 4, sin decir qué `codeResult` lo acompaña | **Parcial**: ArcaOS da `codeResult` = 16 bits bajos del número de excepción en las cuatro causas (sección 5.5); es una inferencia, no un texto |
| Dónde y cómo arma el sistema los registros en la pila del hilo | Nada | **Falta**: lo que el monitor debe construir no tiene texto de IBM |
| Qué se considera «pila inválida» | `XCPT_BAD_STACK` (`toc:853`): registro mal alineado o fuera de los límites de la pila | Parcial: sin la regla exacta |
| `ExceptionInfo` por causa | `bsexcpt.h` y `cp2.inf` se contradicen | **Resuelto por observación** (sección 5.5), salvo `XCPT_LIMIT_ACCESS`, que ArcaOS no usó |

**Corrección del 1 de diciembre de 2026 (Spec H7b, R0).** Este informe
citaba `toc:823` como el nodo que dice que continuar una excepción no
continuable lanza `XCPT_NONCONTINUABLE_EXCEPTION`. El nodo con ese texto es
`cp2.inf` `toc:857` («Continuing a Noncontinuable Exception»), leído el 1 de
diciembre de 2026 con `os2_get_context` del MCP `os2-library` (generación
`sha256:d0770d7a…5da`). Se corrigió la cita en la fila «No continuables»
de esta tabla y en la diferencia 1 de la sección 5.6. La cita de `toc:823`
para la interfaz del manejador no cambia.

## 4. Las sondas (grupo L de S0)

Las cinco compilan (`scripts/s0-build.sh`). Cada una tiene su README con
importaciones y su `reglas.txt`. Los casos están en el comentario de cada
fuente.

| Sonda | Archivo | Qué fija |
| --- | --- | --- |
| `HIJOS` | `test/s0/hijos/hijos.c` | `EXEC_*`, `DosWaitChild` con y sin espera, `TC_*`, hijo que termina antes de la espera, padre que termina con un hijo vivo (D-286, 3) |
| `HERENCIA` | `test/s0/herencia/herencia.c` | Qué se hereda, con qué índice y posición, `DosSetFHState`, `DosDupHandle` nuevo y exacto, compartir heredado, redirección de 0 y 1 (D-287) |
| `PIPES` | `test/s0/pipes/pipes.c` | Lectura parcial y bloqueante, capacidad para cuatro `cb`, pipe lleno, fin de datos, escritura sin lectores, redirección de 0 a 2 (D-285) |
| `ABREEXE` | `test/s0/abreexe/abreexe.c` | Ruta de `DosQueryModuleName`, `argv0`, texto tras el entorno, unidad y directorio actuales, y `DosOpen` del propio EXE en 12 combinaciones (P7) |
| `EXCEPCIONES` | `test/s0/excepciones/excepciones.c`, `xcasm.asm` | Cadena, continuación, no continuable, desenrollado, fallas por causa y terminación sin manejador (H7b) |

Dos valores dependen del tiempo, y los dos están declarados en
`test/s0/hijos/README.md`: `antes` supone que el hijo terminó en 2 s, y
`nieto.marca_antes` supone que el nieto todavía espera. Los dos supuestos se
cumplieron.

## 5. Resultados en ArcaOS

Corrida de `S0.CMD L` del 24 de noviembre de 2026, en ArcaOS 20.45. Todas
las salidas terminan con su línea `fin`. Los archivos están en
`docs/investigacion/s0/2026-11-24/`; cito cada uno por su nombre.

### 5.1 `HIJOS` (`HIJOS.TXT`)

| Caso | Resultado | ¿Coincide con IBM? |
| --- | --- | --- |
| `sync` | `exec` 0, `terminate` 0, `result` 42 | Sí |
| `asyncres` | `pid_no_cero` 1; `DosWaitChild(WAIT)` 0, `terminate` 0, `result` 9, el mismo PID | Sí |
| `async` | `pid_no_cero` 1; `DosWaitChild(WAIT)` sobre su PID: 128 | Ver nota 1 |
| `vivo` | `NOWAIT` 129; `DosKillProcess` 0; `WAIT` 0, `terminate` 3, `result` 0; un segundo `DosKillProcess` sobre el PID ya recogido: 303 | Sí |
| `antes` | El hijo terminó antes de la espera: `NOWAIT` 0, `terminate` 0, `result` 5 | Sí: el resultado se conserva |
| `cualquiera` | Dos esperas con `pid` 0: 0 y 0; resultados 11 y 12, cada uno con su PID; la tercera: 128 | Sí |
| `sin_hijos` | `NOWAIT` 128 y `WAIT` 128, sin esperar | Sí (128 está en la lista) |
| `pid_ajeno` | PID 1 y PID 0x7FFF, que no son hijos: 128 los dos | No es 303 ni 184; 128 está en la lista |
| `invalidos` | `action` 2 y `option` 2: 13 (`ERROR_INVALID_DATA`) | Está en la lista, pero no es 87 |
| `acceso` | Escritura en 0x10 sin manejador: `terminate` 4, `result` 5 | `terminate` sí; ver 5.5 |
| `division` | `terminate` 4, `result` 155 | Igual que `DLLTERM` (5 de noviembre) |
| `harderror` | `EXERNOM.EXE`: `terminate` 1, `result` 14 | `terminate` igual que `IMPNOMBRE` |
| `hilo1` | `DosExit(EXIT_THREAD, 13)` del único hilo: `terminate` 0, `result` 13 | Sin texto de IBM |
| `nieto` | El hijo termina con 21 y su nieto sigue vivo; `DCWA_PROCESSTREE` con `NOWAIT` sobre el hijo ya recogido: 129; `pid` 0: 128; 4 s después, la marca del nieto existe (0) | Ver nota 2 |

Nota 1. El hijo de `EXEC_ASYNC` descarta su resultado, y la espera sobre su
PID da 128 (`ERROR_WAIT_NO_CHILDREN`). `cp1.inf` (`toc:1949`) dice que
`DosWaitChild` espera también a los hijos sin código de resultado. No sé si
el hijo seguía vivo cuando empezó la espera, así que esta observación no
distingue entre «no espera a los hijos de `EXEC_ASYNC`» y «el hijo ya había
terminado y no dejó resultado».

Nota 2. **Un padre que termina deja vivos a sus hijos**: el nieto escribió
su marca 2 s después de que su padre terminara. Mientras el nieto vive, el
árbol del hijo recogido sigue «incompleto» (129), y el abuelo no puede
esperar al nieto con `pid` 0 (128).

`acceso.result` 5, `division.result` 155 y `harderror.result` 14 no tienen
texto de IBM. La sección 5.5 propone una regla para los dos primeros.

### 5.2 `HERENCIA` (`HERENCIA.TXT`)

Los números de handle son relativos a A, el primer archivo que abre el
padre.
- **Modos.** A 0x42, B 0xC2, C 0x22 y F 0x6042, como se pidieron.
- **Herencia con el mismo índice.** El hijo usa los números del padre: A, C
  y F son válidos, y B (`OPEN_FLAGS_NOINHERIT`) da 6.
- **Posición compartida.** El hijo ve A en la posición 3, lee «3», y
  después el padre está en 4. Con C pasa lo mismo: el hijo lee «D».
- **Bits que se heredan.** En el hijo, F tiene el modo **0x2042**: perdió
  `OPEN_FLAGS_WRITE_THROUGH` (0x4000) y **conservó**
  `OPEN_FLAGS_FAIL_ON_ERROR` (0x2000). `cp1.inf` dice que ninguno de los dos
  se hereda (sección 5.6).
- **Compartir heredado.** El hijo no puede abrir el archivo de C con
  escritura (32), porque el padre lo tiene con «deny write». Sí puede abrir
  el de A (0).
- **`DosSetFHState`.** `mode` 0x80 da 0 y el modo queda en 0xC2: los bits
  de acceso y de compartir se conservan. El modo consultado con 0x80
  (0xC2) da 87, y 0x8000 y 0x100 dan 87; ninguno de los tres cambia el
  estado. B con 0 da 0 y queda en 0x42, y el hijo lo hereda. Un handle
  inválido da 6.
- **`DosDupHandle` nuevo.** Da 0 con el handle A + 6, el primero libre.
  **La copia no hereda el `NOINHERIT` de A**: A estaba en 0xC2 y la copia
  queda en 0x42. Comparten la posición, que pasa a 7. Cerrar la copia no
  afecta a A.
- **`DosDupHandle` con destino exacto.** Un destino abierto (C) se cierra y
  pasa a ser la copia de B, con su modo y su posición (4). Un destino **no
  abierto** (A + 10) da 0. `cp1.inf` dice que el destino debe ser un handle
  estándar o uno abierto, y lista 114 (sección 5.6). Un origen inválido da 6.
- **Corrección (H7 R3, 29 de noviembre de 2026).** Este informe decía que un
  destino «muy alto» (0x10000) también daba 0. La corrida de R3
  (`docs/investigacion/s0/2026-11-29d/HERENCIA.TXT`, caso `dup_limite`)
  muestra que ArcaOS usa solo los 16 bits bajos del destino: 0x10000 era el
  handle 0, que la copia de B cerró y reemplazó. No era un destino alto.
- **Redirección.** Con 0 y 1 del padre llevados a dos archivos, el hijo leyó
  «ENTRADA» por 0 y escribió «ECO:ENTRADA» por 1. Mientras duró, el handle 1
  tuvo el modo del archivo (0x42), y después volvió a 0x21.

**Desconocido.** Entre los handles del padre hay huecos: B = A + 2,
C = A + 3 y F = A + 5. En `PIPES`, el extremo de escritura es el de lectura
+ 2. En el hijo hay 5 handles válidos entre A y A + 16, cuando el padre
heredable tenía 3. La sonda no dice qué son esos handles intermedios. Los
deltas absolutos no deberían compararse con os2sel4 sin entender esto.

### 5.3 `PIPES` (`PIPES.TXT`)

- `DosCreatePipe(4096)` da 0. El extremo de lectura tiene el modo 0x10 (solo
  lectura, «deny read write») y el de escritura 0x11. `DosQueryHType` da
  tipo 2 (pipe) en los dos, con atributos 3 y 5.
- Una lectura es **parcial**: de 10 bytes escritos, una lectura de 4 da 4
  («0123») y una de 100 da los 6 restantes.
- `DosWrite` y `DosRead` de 0 bytes dan 0 con 0 bytes.
- **Capacidad.** `cb` 1 da 1 byte, y `cb` 4096 da 4096. Tanto `cb` 0 como
  `cb` 65536 dan **512 bytes**. Infiero que 0 pide el tamaño por omisión y
  que 65536 se trunca a 16 bits, es decir, a 0. Una sola corrida no lo
  prueba.
- **Pipe lleno.** Un `DosWrite` de 4196 bytes en un pipe de 4096 espera
  hasta escribir todo (APIRET 0 y 4196 bytes). No es una escritura parcial.
- **Lectura bloqueante.** Espera hasta que llegan datos y devuelve 5 bytes.
- **Fin de datos.** Solo llega cuando se cierran **todas** las copias del
  extremo de escritura: entonces la lectura da 0 con 0 bytes.
- **Escritura sin lectores.** Da 109 (`ERROR_BROKEN_PIPE`) con 0 bytes.
- **Redirección.** Con 0 a 2 del hijo llevados a dos pipes y los extremos
  del padre marcados `NOINHERIT`, el padre recibió «O:ENTRADAE:07». El
  hijo terminó con 0.

### 5.4 `ABREEXE` (`ABREEXE.TXT`, `ABREEXE-LOCAL.TXT`)

Las dos salidas difieren solo en las tres rutas.

| Campo | Desde `Y:\S0` | Variante `LOCAL` |
| --- | --- | --- |
| `DosQueryModuleName` | `Y:\S0\ABREEXE.EXE` | `C:\VAR\TEMP\S0ABRE\ABREEXE.EXE` |
| `argv0` | `ABREEXE.EXE` (como se escribió) | `C:\var\temp\S0ABRE\ABREEXE.EXE` (como se escribió) |
| Texto tras el entorno | `Y:\S0\ABREEXE.EXE` | `C:\VAR\TEMP\S0ABRE\ABREEXE.EXE` |

- `DosQueryModuleName` y el texto que sigue al entorno dan la misma ruta:
  completa, con unidad y **en mayúsculas**. `argv0` conserva lo que escribió
  quien lanzó el programa.
- `DosQueryModuleName` da 24 con `cbName` 4 y también con la longitud
  exacta sin lugar para el cero.
- La unidad actual es 25 (Y:) y el directorio actual «s0», en las dos
  variantes.
- **Abrir el propio EXE.** Con acceso de lectura y «deny write» o «deny
  none», `DosOpen` da 0 con acción 1 (abierto), lee «MZ» y el tamaño es
  4621. Con «deny read» o «deny read write», da 32. **Con cualquier acceso
  de escritura, da 32**, en las dos unidades. Dos aperturas simultáneas de
  lectura («deny write» y «deny none») dan 0 y 0.
- `DosOpen` por `argv0`, por el nombre solo (desde el directorio actual) y
  por la ruta en minúsculas da 0. En `LOCAL`, el nombre solo abrió
  `Y:\S0\ABREEXE.EXE`, otra copia del mismo binario, y no el EXE en
  ejecución.

### 5.5 `EXCEPCIONES` (16 salidas `EXCEPCIONES-*.TXT`)

- **Cadena (`CADENA`).** `fs:[0]` empieza en −1 (`END_OF_CHAIN`).
  `DosSetExceptionHandler` escribe −1 en `prev_structure` del primer
  registro, y la dirección del primero en el segundo. Con
  `DosRaiseException` de 0xE0001234, el interior se llama primero y el
  exterior después (LIFO). Cada uno recibe su propio registro, las banderas
  en 0, un parámetro (0x55), `ContextFlags` 7 y `ExceptionAddress` igual al
  EIP del contexto. `DosRaiseException` vuelve con 0. Quitar los registros
  deja `fs:[0]` en el anterior y después en −1. Quitar uno que ya no está da
  87.
- **Continuación (`CONTINUAR`).** Una lectura en 0x10 da 0xC0000005 con
  `info0` 1, de lectura. El manejador cambió ECX en el contexto (offset
  0x90) y devolvió `XCPT_CONTINUE_EXECUTION`. La instrucción volvió a
  ejecutarse y leyó la variable (0x5A5A1234). Esto confirma el offset de
  `CONTEXTRECORD`.
- **No continuable (`NOCONT`).** El manejador «continuó» una excepción con
  `EH_NONCONTINUABLE`. La segunda llamada fue **0xC0010001
  (`XCPT_PROCESS_TERMINATE`)** con las banderas en 1, no
  `XCPT_NONCONTINUABLE_EXCEPTION`. ArcaOS escribió en el handle 2 «SYS1808:
  The process has stopped. The software diagnostic code (exception code) is
  1234». El `errorlevel` fue 99 y no el 98 que pidió el manejador: **no sé
  por qué**.
- **Desenrollado (`DESENROLLAR`).**
  - Hacia el registro exterior, solo se llama al interior, con 0xC0000026
    (`XCPT_UNWIND`), banderas 2 (`EH_UNWINDING`) y `ContextFlags` 3. El
    control llega al destino con ESP 12 bytes por debajo del guardado, es
    decir, con los tres argumentos todavía en la pila. `fs:[0]` queda en
    el exterior.
  - Con `END_OF_CHAIN`, se llama a los dos y el control llega al destino:
    el hilo no termina, y `fs:[0]` queda en −1.
- **Desenrollado de salida (`UNWIND0`).** `DosUnwindException(0)` llama al
  manejador una vez, con 0xC0000026 y banderas 6 (`EH_UNWINDING` y
  `EH_EXIT_UNWIND`). El proceso, de un solo hilo, termina con
  `errorlevel` 0.
- **Fallas por causa (D-279, 2).** Todas dan 0xC0000005 con dos parámetros
  y `ExceptionAddress` igual al EIP:

| Variante | Causa | `info0` | `info1` |
| --- | --- | --- | --- |
| `LEER0` | Lectura plana en 0x10 | 1 (lectura) | La dirección |
| `RESERVADO` | Lectura plana de una página reservada sin comprometer | 1 | La dirección |
| `SOLOLECTURA` | Escritura plana en una página de solo lectura | 2 (escritura) | La dirección |
| `SEL_LIBRE` | Cargar ES con el selector *tiled* de una región liberada | 8 (`XCPT_SPACE_ACCESS`) | El selector con RPL en 0 (0x34 por 0x37) |
| `SEL_RESERVADO` | Cargar ES con el de una región solo reservada | 8 | El selector con RPL en 0 |
| `SEL_GDT` | Cargar ES con 0xFFF8, fuera del límite de la GDT | 8 | 0xFFF8 |
| `SEL_LIMITE` | Leer en `límite + 1` de un selector *tiled* de 4 KB (LSL 0xFFF) | **0** (desconocido) | **−1** |
| `SEL_SOLOLECTURA` | Escribir por el selector de un objeto de solo lectura | **0** | **−1** |
| `DIVISION` | División entera por cero, con manejador | 0xC000009B, sin parámetros | — |

  Con esto, «selector inexistente» y «no presente» no se distinguen: una
  región liberada y una reservada dan lo mismo, porque las dos carecen de
  descriptor (como mostró `LDT` en H6b). «Fuera del límite» y «solo
  lectura» tampoco se distinguen: las dos dan `info0` 0 e `info1` −1.
  ArcaOS no usó `XCPT_LIMIT_ACCESS` (0x10) en ningún caso.
- **Sin manejador (`PADRE`).** Las cuatro causas dan `terminate` 4. El
  `result` es 5 (acceso), 4660 = 0x1234 (excepción de usuario), 4660 (no
  continuable) y 155 = 0x9B (división). **Inferido:** `codeResult` son los
  16 bits bajos de `ExceptionNum`. Concuerda con los cuatro casos, con
  `HIJOS.acceso` y con el texto de SYS1808, pero no tiene texto de IBM.

### 5.6 Diferencias entre ArcaOS y la documentación de IBM

1. **No continuable.** Si un manejador continúa una excepción no
   continuable, ArcaOS entrega `XCPT_PROCESS_TERMINATE` y termina el
   proceso con SYS1808. `cp2.inf` (`toc:857`; corregido, ver la nota de
   la sección 3) dice que entrega
   `XCPT_NONCONTINUABLE_EXCEPTION` (0xC0000024).
2. **`ExceptionInfo[1]`.** Con `XCPT_SPACE_ACCESS` es el selector, como
   dice `bsexcpt.h` y no `cp2.inf`. Con las fallas de límite y de solo
   lectura por selector, `info0` es 0 y no `XCPT_LIMIT_ACCESS`, aunque
   `info1` es −1, como dice `bsexcpt.h` para el límite.
3. **Herencia de `FAIL_ON_ERROR`.** El bit 0x2000 se hereda; `cp1.inf`
   (`toc:1158`, `toc:1593`) dice que no.
4. **`DosDupHandle` con destino no abierto.** Da 0 con A + 10; `cp1.inf`
   (`toc:372`, `toc:373`) dice que el destino debe estar abierto y lista
   114. Corregido en R3: el 0 con 0x10000 no era un destino alto, sino el
   handle 0, por el recorte a 16 bits que hace ArcaOS (ver la corrección de
   la sección 5.2).
5. **`DosDupHandle` y la herencia.** La copia no conserva el `NOINHERIT` del
   original; `cp1.inf` (`toc:375`) dice que la duplicación «ties all
   handle-specific information».
6. **`DosWaitChild` con argumentos inválidos.** Da 13 y no 87. Los dos
   valores están en la lista de `toc:1947`, así que no es una contradicción
   estricta, pero desmiente la expectativa.

**Clasificación (decisión del usuario, 24 de noviembre de 2026):**

| Diferencia | Clasificación |
| --- | --- |
| 1. No continuable | Se difiere a H7b |
| 2. `ExceptionInfo` | Se difiere a H7b |
| 3. Herencia de `FAIL_ON_ERROR` | Se adopta lo observado en H7 |
| 4. `DosDupHandle` con destino no abierto | Se adopta lo observado solo en los casos probados (A + 10). La aceptación de 0x10000 no es una regla general: los límites se validan con la sonda en R3. Corrección de R3: 0x10000 era el handle 0, por el recorte a 16 bits |
| 5. `DosDupHandle` no conserva `NOINHERIT` | Se adopta lo observado |
| 6. `DosWaitChild` devuelve 13 | Se adopta solo para los dos casos exactos probados: `action` 2 con `DCWW_NOWAIT`, y `option` 2 con `DCWA_PROCESS`, los dos con `pid` 0. No se generaliza a otros argumentos inválidos |

## 6. Evidencia para P7 y su decisión (D-288)

**Decidido en D-288:** `C:` es el volumen `ram` y `D:` el volumen
`bootfs`, de solo lectura. La ruta del módulo pasa a `D:\<NOMBRE>`. Se
aplica en R1. La evidencia que sigue es la que se presentó.

- **Verificado:** para ArcaOS, la ruta con que se carga un EXE es la que el
  programa ve en `DosQueryModuleName` y tras el entorno: completa, con
  unidad y en mayúsculas. `DosOpen` de esa ruta abre el mismo archivo y los
  mismos bytes, en el disco de arranque y en la carpeta compartida.
- **Verificado:** con el EXE en ejecución, solo se admite la lectura con
  «deny write» o «deny none». Cualquier acceso de escritura, y «deny read» o
  «deny read write», dan 32 (`ERROR_SHARING_VIOLATION`).
- **Inferido, para R1:** con D-288, `DosOpen("D:\<NOMBRE>")` debe abrir los
  mismos bytes que cargó el cargador (D-280, 2), y una apertura con
  escritura del EXE en ejecución debería dar 32 y no un error de volumen de
  solo lectura, para coincidir con ArcaOS.
- **Desconocido:** qué ve un programa cargado desde un volumen distinto del
  directorio actual cuando abre su nombre solo. En `LOCAL`, el nombre solo
  resolvió al directorio actual y no a la carpeta del EXE.

## 7. os2sel4

**Verificado** con `scripts/s0-dual.sh` (24 de noviembre de 2026): ninguna
de las cinco corre hoy, porque el mapa de `api/` no tiene sus ordinales.

```
ABREEXE no corre: DOSCALLS.320
EXCEPCIONES no corre: DOSCALLS.283 DOSCALLS.354 DOSCALLS.355 DOSCALLS.356
HERENCIA no corre: DOSCALLS.221 DOSCALLS.260 DOSCALLS.276 DOSCALLS.283
HIJOS no corre: DOSCALLS.235 DOSCALLS.280 DOSCALLS.283
PIPES no corre: DOSCALLS.221 DOSCALLS.239 DOSCALLS.260 DOSCALLS.276 DOSCALLS.280 DOSCALLS.283
```

**Decidido (opción a):** el binario que corrió en ArcaOS queda en el
commit de R0 y corre en os2sel4 en la ronda que implemente sus APIs (R1 a
R5). En R0 no hubo corridas en B.

Las referencias normalizadas ya están en `test/fixtures/s0/` (20 archivos).
Los `reglas.txt` siguen siendo los iniciales. Se revisan cuando cada sonda
corra en os2sel4: los huecos de handles (sección 5.2), las rutas de
`ABREEXE` y las diferencias de la sección 5.6 necesitan una decisión cada
una, y no las tomo aquí.

## 8. Verificado, inferido y desconocido

- **Verificado:**
  - P0 en el código (sección 1).
  - Los ordinales en la tabla IMPDEF de `os2386.lib`.
  - Las firmas y constantes en los encabezados.
  - Los nodos de `cp1.inf` y `cp2.inf` citados.
  - Todo lo que la sección 5 da como resultado de la corrida.
  - El offset de ECX en `CONTEXTRECORD`, confirmado por el caso
    `CONTINUAR`.
  - Que los binarios de `out/s0/` son los que corrieron: son idénticos
    byte a byte a los de la carpeta compartida.
- **Inferido:**
  - Que `codeResult` sea los 16 bits bajos del número de excepción.
  - Que la capacidad por omisión de un pipe sea 512 bytes y que `cb` se
    trunque a 16 bits.
  - Las dos consecuencias para os2sel4 de la sección 6.
- **Desconocido:**
  - Los handles intermedios de la sección 5.2.
  - El `errorlevel` 99 de `NOCONT`.
  - Si `DosWaitChild` espera a un hijo de `EXEC_ASYNC` todavía vivo.
  - Qué hace ArcaOS con `XCPT_LIMIT_ACCESS`, si es que lo usa.
  - El `codeResult` de un `TC_HARDERROR` (14 en esta corrida).

## 9. Pendientes

- **Antes de R2 (resuelto el 25 de noviembre de 2026):** si `DosWaitChild`
  espera a un hijo de `EXEC_ASYNC` que sigue vivo. Lo fija el caso
  `async_vivo` de `HIJOS` en ArcaOS 20.45: corridas
  `docs/investigacion/s0/2026-11-25/` (`d48ecc7`) y
  `docs/investigacion/s0/2026-11-25b/` (`830071f`).
  - **Verificado:** con el hijo vivo, `DosWaitChild(NOWAIT)` sobre su PID da
    129 (`ERROR_CHILD_NOT_COMPLETE`). `DosWaitChild(WAIT)` no vuelve antes de
    que el hijo escriba su marca, y devuelve 128 (`ERROR_WAIT_NO_CHILDREN`)
    sin `RESULTCODES`. Después, cualquier espera sobre ese PID da 128.
  - **Inferido:** que `WAIT` dura exactamente hasta la salida del hijo. El
    hijo escribe la marca justo antes de terminar; el instante de la salida
    no se midió.
  - **Documentado:** `cp1.inf` (`toc:1949`) dice que `DosWaitChild` espera
    también a los hijos sin código de resultado. No fija el APIRET: el 128
    es observado.
  - Esto explica la nota 1 de la sección 5.1: la espera del caso `async`
    pudo empezar con el hijo vivo o ya terminado, y en los dos casos da 128.
- **Para R3:** la causa de los huecos entre los handles que abre el padre
  (sección 5.2), y los límites de `DosDupHandle` con destino no abierto
  (diferencia 4 de la sección 5.6).
- **Para H7b:** el `errorlevel` 99 de `NOCONT`, y los dos faltantes de
  `cp2.inf` para D-105: cómo arma el sistema los registros en la pila del
  hilo, y el `codeResult` de una terminación sin manejador.
- **D-04:** ~~la verificación de los ordinales en el chat~~ hecha el 24 de noviembre de 2026 (sección 3).

## 10. Reproducibilidad de los binarios

**Verificado** el 24 de noviembre de 2026. Después del commit `e3cde5b`,
con el árbol limpio, se recompilaron las sondas en el contenedor
(`container_run scripts/s0-build.sh`, sin copiar a la carpeta compartida).
Los SHA-256 de `out/s0/` se compararon con los de los binarios que
corrieron en ArcaOS (`docs/investigacion/s0/2026-11-24/binarios/`, los
mismos de `RECOLECCION.txt`). **Los siete son idénticos**: `HIJOS.EXE`,
`HERENCIA.EXE`, `PIPES.EXE`, `ABREEXE.EXE`, `EXCEPCIONES.EXE`,
`EXERNOM.EXE` e `IMPN.DLL`. Como la compilación es reproducible byte a
byte, no hizo falta una comparación funcional ni repetir las corridas en
ArcaOS. Las fuentes de `e3cde5b` producen exactamente los binarios
observados.
