# Spec H7b: entrega de excepciones (hito 7, etapa 2)

- Estado: **borrador para revisión** (1 de diciembre de 2026). Dirección
  arquitectónica aprobada por el usuario el 1 de diciembre de 2026 (P1 a P6,
  con precisiones) y registrada en D-297 a D-302. **No se implementa nada
  hasta revisar y aprobar esta spec.**
- Depende de: etapa 1 de H7 cerrada (`8b666c2`).
- Decisiones aplicables: D-04, D-43, D-58, D-86, D-90, D-92, D-94, D-105,
  D-106, D-120, D-128, D-143, D-172, D-178, D-186, D-200, D-203, D-248,
  D-250, D-279, D-284, D-286, D-293, D-297 a D-302.

## Contexto consultado

- **Mecanismo de conocimiento** (T0 oficial, publicación `d70ff1d`, fijada en
  el repositorio `04594c8`, anterior a `8b666c2`). Las seis operaciones sobre
  D-105, D-223 y D-279. Paquete: `out/contexto-h7b-2026-12-01/` (fuera de
  Git). D-105 y D-223 están `extracted_uninterpreted`; de D-279 hay
  disposiciones revisadas y una incertidumbre documentada,
  `D-279/puntero-invalido` (provisional). D-284, D-290 a D-293 y las API de
  excepciones están fuera del piloto: se consultaron los originales.
- **Originales del repositorio:** D-90, D-92, D-105, D-223, D-279, D-284,
  D-286, D-290 a D-293; informe de R0 de H7
  (`docs/investigacion/h7/2026-11-24/README.md`, secciones 3, 5.5, 5.6, 8 y
  9); `test/s0/excepciones/excepciones.c`; `monitor/monitor.c`;
  `servers/os2/os2.c`; `idl/os2/os2proc.toml`; `guest/doscalls/README.md`.
- **IBM** (MCP `os2-library`, generación `sha256:d0770d7a…`, textos sin
  verificar): `cp2.inf` `toc:857` (`XCPT_NONCONTINUABLE_EXCEPTION`) y
  `toc:858` (`XCPT_PROCESS_TERMINATE`); `cp1.inf` `toc:1755` a `toc:1760`
  (`DosSetSignalExceptionFocus`) y `toc:36` a `toc:41`
  (`DosAcknowledgeSignalException`). El resto, por las citas del informe de
  R0. **Corrección de localizador:** el informe de R0 cita `toc:823` para la
  no continuable; el nodo con ese texto es `toc:857`.
- **OS/2 PPC** (*A First Look*, sección 4.1.3.10, físicas 86 y 87;
  `ibm_official`, procedencia inferida, texto sin verificar, página impresa
  sin mapear): el componente de excepciones del servidor OS/2 emula las API
  de excepciones y atiende las del micronúcleo; un «system exception server»
  recibe las de hardware y las traduce a excepciones OS/2; un «application
  exception server» atiende las que resultan de las API; el mismo servidor
  amplía la pila ante la página de guarda. Las señales no aparecen (búsqueda
  sin resultados).

## Clasificación de los comportamientos

Cada comportamiento de esta spec lleva una de estas marcas:

| Marca | Significado |
| --- | --- |
| **[DOC]** | Documentado por IBM, con fuente y localizador |
| **[OBS]** | Observado en ArcaOS 5.0.8 (20.45), con la corrida que lo sostiene |
| **[INF]** | Inferido de observaciones; no certificado |
| **[PROV]** | Decisión provisional de os2sel4, sin evidencia suficiente; se revisa con evidencia |
| **[PROPIA]** | Elección de implementación no observable por las aplicaciones |
| **[DESC]** | Desconocido; R0 lo resuelve o queda como pendiente |

Lo observado prevalece sobre lo documentado (D-178). Una diferencia entre
[OBS] y [DOC] se registra como tal, sin calificar a ArcaOS de erróneo.

## Objetivo y alcance

- **Incluye:**
  - entrega de las excepciones síncronas por la cadena de `fs:[0]` (D-105,
    precisada por D-297), con el despachador en DOSCALLS;
  - `DosSetExceptionHandler` (354), `DosUnsetExceptionHandler` (355),
    `DosRaiseException` (356) y `DosUnwindException` (357, hoy
    `provisional`);
  - traducción de las fallas por causa y revisión de D-279 (2) (D-302);
  - terminación sin manejador, con `TC_EXCEPTION` y la regla de
    `codeResult`;
  - semántica síncrona de `DosSetSignalExceptionFocus` (378) y
    `DosAcknowledgeSignalException` (418), sin entrega de señales (D-301);
  - la semántica de `XCPT_PROCESS_TERMINATE` **solo después de R0** (D-300).
- **Excluye:**
  - entrega asíncrona: `XCPT_ASYNC_PROCESS_TERMINATE` a otros hilos y
    `XCPT_SIGNAL` (D-106);
  - cambios a `DosExit` antes de la decisión de P4 (D-300);
  - páginas de guarda y crecimiento de la pila
    (`XCPT_GUARD_PAGE_VIOLATION`);
  - `DosSendSignalException` (379);
  - los pendientes fuera de H7 listados en H7 (sección «Resultado de la
    etapa 1»), salvo decisión.

## Contraste con OS/2 PPC (D-186)

| Decisión vigente | OS/2 PPC | Conflicto | Resolución |
| --- | --- | --- | --- |
| D-105: el monitor traduce, arma los registros y salta al despachador | El servidor OS/2 traduce las excepciones del micronúcleo | Quién traduce y decide | D-297: la personalidad traduce y decide; el monitor conserva el contexto y la entrega |
| D-105: la cadena la recorre DOSCALLS | Un componente del servidor atiende las excepciones de las API | El servidor no puede ejecutar manejadores del invitado | D-298: API en DOSCALLS; terminación y continuación pasan por la personalidad y el monitor |
| Sin decisión de señales | No documentado | No hay | D-301 |
| Sin decisión de páginas de guarda | El servidor amplía la pila | No hay | Fuera de H7b, pendiente |

## Modelo

### 1. Ruta de una falla de hardware (D-297)

```
falla en el invitado ──► monitor: captura el contexto
                            │  os2proc.exception (datos en bruto de la falla)
                            ▼
                         os2: traduce por causa y decide
                            │  respuesta: ENTREGAR (número, banderas, parámetros) o TERMINAR
                            ▼
              ENTREGAR ──► monitor: valida el destino, escribe los registros en
                            la pila del hilo, salta al despachador de DOSCALLS
              TERMINAR ──► ruta de terminación vigente (D-90, D-250)
despachador ──► cadena fs:[0] ──► CONTINUE_EXECUTION ──► monitor carga el contexto
                               └► fin de la cadena  ──► os2: termina con TC_EXCEPTION
```

Reparto de responsabilidades:

| Responsabilidad | Componente |
| --- | --- |
| Detectar la falla y capturar el contexto del vCPU | Monitor (sin cambio) |
| Traducir la causa a número `XCPT_*` y parámetros | `os2`, con su parte `arch` (D-143) |
| Decidir entregar o terminar | `os2` |
| Validar el destino, escribir los registros y transferir el control | Monitor (sin cambio de dueño) |
| Validar y cargar un contexto al continuar | Monitor |
| Recorrer la cadena y llamar a los manejadores | Despachador de DOSCALLS |
| Terminar el proceso y fijar `RESULTCODES` | `os2` (sin cambio) |

`os2proc.exception` pasa a responder la acción (modifica D-90: el hilo ya no
espera siempre tras informar). Campos exactos de la respuesta: R2.

### 2. Las API (D-298)

| API | Dónde | Notas |
| --- | --- | --- |
| 354 `DosSetExceptionHandler` | Local en DOSCALLS | Opera sobre `fs:[0]` y el registro |
| 355 `DosUnsetExceptionHandler` | Local en DOSCALLS | 87 si el registro no está [OBS `CADENA`] |
| 356 `DosRaiseException` | DOSCALLS: arma los registros y llama al despachador | Continuar pasa por el monitor (sección 3); la terminación, por `os2` |
| 357 `DosUnwindException` | DOSCALLS | Con 0 (salida) termina el hilo por la ruta de `DosExit`; semántica y pruebas propias |
| Despachador | DOSCALLS, no exportado | Fin de cadena: operación privada hacia `os2` |
| 378, 418 | Remotas en `os2proc` | Estado de la personalidad (D-301) |

354 y 355 son las únicas que se resuelven manipulando `fs:[0]`. 356 y 357
tienen semántica y pruebas propias: armado de registros, continuación,
desenrollado, transferencia del control y terminación. Las operaciones
privadas nuevas (fin de cadena sin manejador; continuación con contexto)
usan ordinales del rango privado `0xFFxx` de DOSCALLS, que asigna R1 sin
reutilizar los existentes (`0xFFF0` a `0xFFF6`).

### 3. ABI del manejador y marco en la pila (D-299)

Lo que ve un manejador es compatible con OS/2; dónde y cómo se colocan los
registros es [PROPIA].

| Elemento | Clasificación |
| --- | --- |
| Llamada `_System` con `(pReport, pRegistro, pContexto, pDespachador)` y retorno `XCPT_CONTINUE_*` | [DOC] `cp2.inf` `toc:823`, `toc:824`, `toc:829` |
| `EXCEPTIONREPORTRECORD`, `CONTEXTRECORD`, `EXCEPTIONREGISTRATIONRECORD` | [DOC] `cp2.inf` `toc:181` a `toc:190`, `toc:32`; offsets de `bsexcpt.h`; offset de ECX [OBS `CONTINUAR`] |
| Cada manejador recibe su propio registro; orden LIFO | [DOC] `toc:811`; [OBS `CADENA`] |
| `ContextFlags` 7 en la entrega, 3 en el desenrollado; `ExceptionAddress` = EIP | [OBS `CADENA`, `DESENROLLAR`] |
| El contexto modificado se aplica al continuar y la instrucción se reejecuta | [OBS `CONTINUAR`] |
| Contenido de `pDespachador` | [DESC] |
| Estado al entrar al manejador (EFLAGS.DF, segmentos, alineación de ESP) | [DESC] → R0, variante `PILA` |
| Excepción dentro de un manejador (`EH_NESTED_CALL`, registro anidado) | [DESC] → R0, variante `ANIDADA` |
| Posición de los registros: debajo del ESP de la falla, alineados a 4 | [PROPIA] |

**Validación.** El monitor solo comprueba que el marco cae en memoria del
invitado escribible y alineada (D-86, D-94). Que un registro de la cadena
esté dentro de los límites de la pila del hilo (`XCPT_BAD_STACK`,
`cp2.inf` `toc:853`, regla exacta no documentada) lo comprueba el
despachador con los límites del TIB.

**Pila inválida [PROV].** Si el marco no se puede escribir, el monitor lo
informa una vez a `os2` y el proceso termina con `TC_EXCEPTION` y el
`codeResult` de la excepción original. No hay evidencia de ArcaOS.

**Continuación.** El despachador pide al monitor, con una operación privada,
cargar el `CONTEXTRECORD` según `ContextFlags`. El monitor valida los
selectores antes de escribirlos en el VMCS (un selector inválido haría fallar
la entrada a la VM). Un contexto con un selector inválido termina el proceso
[PROV], hasta tener evidencia.

### 4. Terminación y `XCPT_PROCESS_TERMINATE` (D-300)

- Sin manejador que resuelva: `TC_EXCEPTION` (4) [DOC `cp1.inf` `toc:514`];
  `codeResult` = 16 bits bajos del número [INF; OBS 5, 155 y 4660 en
  `PADRE`]. Acción por omisión, terminar el proceso [DOC, cada nodo de
  excepción].
- `NOCONT` [OBS]: segunda llamada con 0xC0010001 y banderas 1, SYS1808 en el
  handle 2, errorlevel 99 [DESC]. [DOC `toc:857`] prevé
  `XCPT_NONCONTINUABLE_EXCEPTION`. [DOC `toc:858`]: un hilo recibe
  `XCPT_PROCESS_TERMINATE` después de llamar a `DosExit`. **Dos lecturas
  posibles, sin resolver:** (a) ArcaOS reemplaza la no continuable por
  `PROCESS_TERMINATE`; (b) ArcaOS termina el proceso y avisa a la cadena con
  el aviso normal de terminación.
- **Hasta la decisión que sigue a R0:** `DosExit` no cambia; ningún
  comportamiento de `XCPT_PROCESS_TERMINATE` se implementa; la entrega
  asíncrona sigue diferida.

### 5. Excepciones de señal (D-301)

| Elemento | Clasificación |
| --- | --- |
| Ordinales 378 y 418 | [DOC] verificados en el chat el 1 de diciembre de 2026 (D-04) con un lector propio de los registros IMPDEF (COMENT 0x88, clase 0xA0, subtipo 01) de `OS2DOC/os2toolkit45/lib/os2386.lib`, SHA-256 `60cb80db…bc4f1a3`: `DosSetSignalExceptionFocus` (y `DosSetSignalExceptionFoc`) @378 y `DosAcknowledgeSignalException` @418, de `DOSCALLS`, con sus alias `Dos32` y en mayúsculas; coinciden con la tabla de H6 R1 |
| `DosSetSignalExceptionFocus(BOOL32 flag, PULONG pulTimes)`; `SIG_UNSETFOCUS` 0, `SIG_SETFOCUS` 1 | [DOC] `cp1.inf` `toc:1755`, `toc:1756` |
| `*pulTimes` = llamadas con `SIG_SETFOCUS` menos llamadas con `SIG_UNSETFOCUS` del proceso | [DOC] `toc:1757` |
| Retornos 0, 1, 300, 303 y 650 | [DOC] `toc:1758`; qué caso da cada uno: [DESC] |
| El proceso pasa a ser el foco de su grupo de pantallas para Ctrl+C y Ctrl+Break | [DOC] `toc:1760` |
| `DosAcknowledgeSignalException(ULONG ulSignalNum)`; señales válidas 1, 3 y 4; retornos 0 y 209 | [DOC] `toc:38` a `toc:40` |
| Cualquier hilo puede llamarla; afecta solo al hilo 1 | [DOC] `toc:41` |
| Confirmación sin señal pendiente; puntero inválido; límite de anidamiento | [DESC] → R0, variante `SENALES` |

Se implementa lo síncrono y verificable: validación de los parámetros,
contador de foco por proceso y foco de la sesión en `os2`, y los códigos de
retorno observados. **Ningún retorno es incondicional.** La entrega real de
`XCPT_SIGNAL` sigue diferida (D-106); mientras tanto ninguna señal se
produce, y se documenta como desviación.

### 6. Fallas por causa (D-302)

Todas con 0xC0000005, dos parámetros y `ExceptionAddress` = EIP [OBS], salvo
la división:

| Causa | `info0` | `info1` | Clasificación |
| --- | --- | --- | --- |
| Lectura plana inválida (dirección baja o página reservada sin comprometer) | 1 | La dirección | [OBS `LEER0`, `RESERVADO`] |
| Escritura plana en página de solo lectura | 2 | La dirección | [OBS `SOLOLECTURA`] |
| Selector sin descriptor (región liberada o solo reservada) | 8 (`XCPT_SPACE_ACCESS`) | Selector con RPL 0 | [OBS `SEL_LIBRE`, `SEL_RESERVADO`] |
| Selector fuera del límite de la GDT | 8 | El selector | [OBS `SEL_GDT`] |
| Fuera del límite del segmento; escritura en segmento de solo lectura | 0 | −1 | [OBS `SEL_LIMITE`, `SEL_SOLOLECTURA`]; difiere de `cp2.inf` |
| División entera por cero | 0xC000009B, sin parámetros | — | [OBS `DIVISION`] |
| `XCPT_LIMIT_ACCESS` | — | — | No observado: no se produce |
| Otras causas (instrucción inválida, privilegiada, punto de ruptura, FPU, ejecución) | Código de `cp2.inf` | Según `cp2.inf` | [DOC] sin [OBS]; R0 agrega `ILEGAL` y `PRIVILEGIADA` si es sencillo |

**D-279 (2), entradas de 16 bits.** Un puntero inválido entrega 0xC0000005
con los valores de la fila que corresponda a su causa [PROV para `VIOCALLS` y
`KBDCALLS`]. R0 agrega en `VIOKBD` un caso dual con selector inválido y
manejador, si es sencillo. No se extiende a otras causas sin evidencia.

### 7. Fallas de comunicación y ausencia de ciclos (D-297)

**Sin ciclos de IPC.** Verificado en el código el 1 de diciembre de 2026:
el monitor no es servidor; `os2proc_exception` (`servers/os2/os2.c`) termina
por la ruta vigente sin llamar al monitor. Invariantes:
1. `os2` decide ENTREGAR sin IPC saliente.
2. TERMINAR usa la ruta de terminación vigente, sin cambios.
3. `os2` nunca llama al monitor.
4. Una falla produce como máximo dos IPC del monitor: el informe y, si
   fracasa la entrega, el aviso de pila inválida o de respuesta malformada.

**Fallas de comunicación:**

| Caso | Comportamiento |
| --- | --- |
| Error de seL4 en `gen_call` del informe | Se registra; el hilo no vuelve al invitado; sin segundo informe (evita bucles). Rige D-58 |
| Respuesta malformada, acción desconocida o número fuera de rango | Un único informe `kind` = 5 (interno, D-92); `os2` termina el proceso; si ese informe también falla, el hilo se detiene |
| Respuesta tardía a un hilo detenido o de otra generación | Sin efecto (D-200) |
| `os2` termina el proceso mientras otro hilo informa una falla | Responde TERMINAR o la respuesta llega tarde; sin entrega |

## Lo que debe fijar R0

1. **Ordinales 378 y 418:** hecho en el chat el 1 de diciembre de 2026
   (sección 5).
2. **Sonda `EXCEPCIONES` ampliada** (mismo binario en ArcaOS y, cuando
   corresponda, en os2sel4):
   - `BUSCAR`: el manejador devuelve `CONTINUE_SEARCH` ante un acceso
     inválido; se registran todas las llamadas (¿llega
     `PROCESS_TERMINATE`?);
   - `DOSEXIT`: manejador registrado y `DosExit(EXIT_PROCESS, n)`; llamadas
     recibidas y `RESULTCODES` (como hijo);
   - `NOCONT_HIJO`: `NOCONT` como hijo de `EXEC_SYNC`, para leer sus
     `RESULTCODES`;
   - `DIRECTO`: acceso inválido sin manejador, lanzado desde CMD, para el
     errorlevel;
   - `PILA`: distancia de los registros al ESP de la falla (informativa, no se
     compara), EFLAGS.DF, segmentos y alineación al entrar al manejador;
   - `ANIDADA`: falla dentro de un manejador (banderas y registro anidado);
   - `QUITAR_MEDIO`: `DosUnsetExceptionHandler` de un registro que no es el
     primero;
   - `ILEGAL` y `PRIVILEGIADA`, si es sencillo.
3. **Sonda `SENALES`:** secuencias de `SIG_SETFOCUS` y `SIG_UNSETFOCUS`,
   `flag` distinto de 0 y 1, `pulTimes` nulo, quitar el foco en 0, anidamiento
   hasta el error, confirmación de 1, 3 y 4 y de valores inválidos, y
   confirmación sin señal pendiente.
4. **`VIOKBD`:** caso dual con selector inválido y manejador, si es sencillo.
5. **Punto de detención después de R0:** decisión de P4
   (`XCPT_PROCESS_TERMINATE` y `NOCONT`) y de la tabla de errores de 378 y
   418, antes de R1.

## Rondas

| Ronda | Contenido |
| --- | --- |
| R0 | Lo de la sección anterior; filas nuevas en `docs/fuentes.md`; decisión de P4 |
| R1 | DOSCALLS: 354 y 355; despachador; 356 con su armado de registros; 357 con desenrollado y salida; operaciones privadas de fin de cadena y de continuación; pruebas propias por API |
| R2 | Monitor y `os2`: `os2proc.exception` con respuesta de acción; traducción por causa (D-302); construcción del marco; carga del contexto; fallas de comunicación (sección 7) |
| R3 | `XCPT_PROCESS_TERMINATE` según la decisión de P4; sin entrega asíncrona |
| R4 | 378 y 418 con la semántica síncrona observada (D-301) |
| R5 | Cierre según D-293 |

## Criterios de aceptación

1. Cada comportamiento implementado lleva su marca de la tabla de
   clasificación en el código o en el mapa, con fuente o corrida.
2. Comparación dual con el mismo binario en ArcaOS y os2sel4 para todas las
   variantes [OBS]; las que dependen de la implementación (distancias de
   `PILA`, valores que dependen de la planificación) no se comparan.
3. Las expectativas de las pruebas se derivan de constantes de `bsexcpt.h` y
   de la IDL, no de números escritos a mano.
4. Pruebas negativas: ciclos de IPC ausentes (sección 7), respuesta
   malformada, marco no escribible, contexto con selector inválido,
   `fs:[0]` corrupto, registro fuera de la pila.
5. `DosExit` sin cambios hasta la decisión de P4; prueba de no regresión de
   S13 (rutinas de terminación).
6. 378 y 418 sin retornos incondicionales; cada código de retorno con su
   caso observado.
7. Cierre de cada ronda con `scripts/ci.sh --run` completo y en verde, y la
   evidencia versionada (D-293). La VM de ArcaOS en pausa antes de cada
   corrida en B (`VMState="paused"`).

## Riesgos y preguntas abiertas

- La lectura (b) de `NOCONT` implicaría que `DosExit` entregue
  `XCPT_PROCESS_TERMINATE` al hilo que llama: toca S13 (D-250).
- La carga de contexto desde el invitado abre una superficie nueva en el
  monitor: validación estricta de selectores y de EFLAGS.
- Un manejador que falla sin fin puede agotar la pila; se resuelve por la
  regla de pila inválida [PROV] hasta observar `ANIDADA`.
- El foco de señales depende del concepto de «grupo de pantallas»; os2sel4
  tiene una sola consola. Se trata como una sesión única [PROV].

## Verificado, inferido y desconocido

- **Verificado:** los ordinales 378 y 418 en `os2386.lib`; los nodos de IBM citados en «Contexto consultado»; la
  ausencia de ciclos en la ruta vigente de `os2proc.exception`;
  `tib_pexchain` inicial en −1 (`lib/os2exec/proceso.c`); 357 `provisional`
  en `api/doscalls.toml`; las observaciones de la sección 5.5 del informe de
  R0 (corridas versionadas).
- **Inferido:** la regla de `codeResult`.
- **Desconocido:** el errorlevel 99; la lectura correcta de `NOCONT`; si un
  `DosExit` común entrega `XCPT_PROCESS_TERMINATE` en ArcaOS; el contenido de
  `pDespachador`; el estado al entrar al manejador; las excepciones anidadas;
  qué error da cada caso de 378 y 418.
