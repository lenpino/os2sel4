# Spec H7b: entrega de excepciones (hito 7, etapa 2)

- Estado: **cerrada** el 3 de diciembre de 2026; R0 a R5 hechas
  (`docs/investigacion/h7b/2026-12-03-r5/README.md`, con los criterios, los
  pendientes y las incidencias). Aprobada el 1 de diciembre de 2026
  (`6c7bd6d`). Dirección arquitectónica: D-297 a D-302. R0 cerrada (`791af1b`, D-293); con su
  evidencia, D-303 a D-305.
- Depende de: etapa 1 de H7 cerrada (`8b666c2`).
- Decisiones aplicables: D-04, D-43, D-58, D-86, D-90, D-92, D-94, D-105,
  D-106, D-120, D-128, D-143, D-172, D-178, D-186, D-200, D-203, D-248,
  D-250, D-279, D-284, D-286, D-293, D-297 a D-305.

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
  - la ruta común de terminación con `XCPT_PROCESS_TERMINATE` (D-303): en
    R1 para las excepciones sin resolver; en `DosExit`, en R3.
- **Excluye:**
  - entrega asíncrona: `XCPT_ASYNC_PROCESS_TERMINATE` a otros hilos y
    `XCPT_SIGNAL` (D-106);
  - cambios a `DosExit` antes del punto de detención de R3 (D-303, 5);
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
| 378 | Local en DOSCALLS, sobre la operación privada `os2proc.signal_focus` (`0xFFFA`) | El estado es de la personalidad (D-301). La parte local escribe `*pulTimes` después de conocer el resultado, como exige D-304 |
| 418 | Remota en `os2proc` (`ack_signal`) | Estado de la personalidad (D-301) |

354 y 355 son las únicas que se resuelven manipulando `fs:[0]`. 356 y 357
tienen semántica y pruebas propias: armado de registros, continuación,
desenrollado, transferencia del control y terminación. Las operaciones
privadas nuevas (fin de cadena sin manejador; continuación con contexto)
usan ordinales del rango privado `0xFFxx` de DOSCALLS, que asigna R1 sin
reutilizar los existentes (`0xFFF0` a `0xFFF6`).

### 3. ABI del manejador y marco en la pila (D-299, D-305)

Lo que ve un manejador es compatible con OS/2; dónde y cómo se colocan los
registros es [PROPIA]. Evidencia de R0: `docs/investigacion/h7b/2026-12-01/`
(sección 3.2).

| Elemento | Clasificación |
| --- | --- |
| Llamada `_System` con `(pReport, pRegistro, pContexto, pDespachador)` y retorno `XCPT_CONTINUE_*` | [DOC] `cp2.inf` `toc:823`, `toc:824`, `toc:829` |
| `EXCEPTIONREPORTRECORD`, `CONTEXTRECORD`, `EXCEPTIONREGISTRATIONRECORD` | [DOC] `cp2.inf` `toc:181` a `toc:190`, `toc:32`; offsets de `bsexcpt.h`; offset de ECX [OBS `CONTINUAR`] |
| Cada manejador recibe su propio registro; orden LIFO | [DOC] `toc:811`; [OBS `CADENA`] |
| `ContextFlags` 7 en la entrega, 3 en el desenrollado; `ExceptionAddress` = EIP | [OBS `CADENA`, `DESENROLLAR`] |
| El contexto modificado se aplica al continuar y la instrucción se reejecuta | [OBS `CONTINUAR`] |
| Al entrar al manejador: EFLAGS.DF sin cambiar, segmentos iguales a los de la falla, ESP alineado a 4 (no a 16) | [OBS `PILA`] |
| Durante la llamada a un manejador, `fs:[0]` no es ningún registro de la aplicación; al volver, es el que estaba | [OBS `PILA`, todas las variantes]; que el despachador inserte un registro propio es [INF] y os2sel4 lo hace así [PROPIA] |
| Falla dentro de un manejador: el manejador ya llamado recibe `EH_NESTED_CALL` (0x10); el exterior, no; `NestedExceptionReportRecord` nulo | [OBS `ANIDADA`]; [DOC] `toc:820` |
| `DosUnsetExceptionHandler` de un registro intermedio: 0 y lo desenlaza sin tocar a los demás; otra vez, 87 | [OBS `QUITAR_MEDIO`] |
| Contenido de `pDespachador` | [DESC]; no se reproduce |
| Posición de los registros respecto del ESP de la falla | [PROPIA]; las distancias de ArcaOS son informativas y no se comparan |

**Validaciones (D-305).**

1. El monitor comprueba que el marco cae en memoria del invitado escribible
   y alineada (D-86, D-94).
2. El despachador comprueba que cada registro sea legible y esté dentro de la
   pila del hilo según el TIB. El resultado si no lo está **no se observó**:
   terminación con `TC_EXCEPTION` y el `codeResult` de la excepción original,
   sin aviso [PROV]. `XCPT_BAD_STACK` (`toc:853`) no se presenta como
   comportamiento demostrado.
3. **Orden de la cadena [OBS `DESORDEN`]:** si el registro siguiente no está
   en una dirección superior a la del actual, después de llamar al manejador
   actual el proceso termina en silencio, sin aviso, desenrollado ni mensaje,
   con `TC_EXIT` y `result` 0; `DosRaiseException` no vuelve. En las
   excepciones de hardware la regla es [PROV] (solo se observó con
   `DosRaiseException`). `DESORDEN` no se interpreta como evidencia de que
   ArcaOS carezca de otras validaciones.

**Pila inválida [PROV].** Si el marco no se puede escribir, el monitor lo
informa una vez a `os2` y el proceso termina con `TC_EXCEPTION` y el
`codeResult` de la excepción original.

**Continuación.** El despachador pide al monitor, con una operación privada,
cargar el `CONTEXTRECORD` según `ContextFlags`. El monitor valida los
selectores antes de escribirlos en el VMCS (un selector inválido haría fallar
la entrada a la VM). Un contexto con un selector inválido termina el proceso
[PROV].

### 4. Terminación y `XCPT_PROCESS_TERMINATE` (D-300, D-303)

Ruta común, observada en R0 (sección 3.1 del informe):

| Paso | Banderas | Clasificación |
| --- | --- | --- |
| 1. La excepción recorre la cadena y nadie la resuelve (fin de la cadena, o un manejador continúa una no continuable) | — | [OBS `BUSCAR`, `NOCONT_HIJO`] |
| 2. La cadena recibe `XCPT_PROCESS_TERMINATE` (0xC0010001), sin parámetros | 0x01 | [OBS]; [DOC] `toc:858` |
| 3. La cadena recibe `XCPT_UNWIND` (0xC0000026), `ContextFlags` 3, con el aviso como `NestedExceptionReportRecord` | 0x16 | [OBS] |
| 4. Termina con `TC_EXCEPTION` y los 16 bits bajos del número original | — | [OBS] 5, 155 y 4660; la regla es [INF] |

- `DosExit(EXIT_PROCESS)` del hilo que llama sigue los pasos 2 y 3 y termina
  con `TC_EXIT` y su código [OBS `DOSEXIT`, `HIJO_DOSEXIT`].
- `XCPT_NONCONTINUABLE_EXCEPTION` no se entrega [OBS]; [DOC] `toc:857` lo
  prevé. Diferencia registrada (D-178).
- **`RESULTCODES`:** los de la primera causa de terminación; se conservan
  hasta el final [OBS `hijo_nocont`: 4 y 4660 con `DosExit(98)` dentro del
  aviso].
- **Reentrada:** un `DosExit` dentro del aviso produce un segundo aviso con
  banderas 0x11 y después `XCPT_UNWIND` con banderas 6; la terminación sigue
  [OBS `hijo_nocont`]. Control: un estado de terminación por hilo, fijado en
  la primera entrada con la causa y los códigos. Un `DosExit` dentro del
  segundo aviso no produce más avisos y termina con los códigos guardados
  [PROV]. Ningún camino reinicia la terminación ni entra en bucle.
- **Errorlevel 99:** CMD.EXE lo da a toda terminación por excepción [INF;
  OBS `DIRECTO` y `DIRECTO_USR`]. Coincide con `S0_XCPT_SALIDA`: una salida
  de S0 con errorlevel 99 se distingue solo por sus líneas `xcpt=`. Las
  sondas nuevas usan otro código de salida.
- **Salida normal (R3; precisión de D-303, 2):** `EXIT_PROCESS`,
  `EXIT_THREAD`, el retorno de la función de un hilo y el retorno de la
  entrada del EXE siguen los pasos 2 y 3 en el hilo que sale [OBS
  `DOSEXIT_HILO`, `RETORNO`: siete casos]. La reentrada en una salida normal
  es [PROV].
- **`DosExitList` (R3):** su rutina corre después del desenrollado, en el
  hilo 1, con `fs:[0]` en el fin de la cadena y el `TC_*` de la causa [OBS
  `LISTA`]. `TERMINSTANCE` va después [INF] (D-250, 1). `LISTA` es solo
  evidencia de ArcaOS: os2sel4 no exporta `DosExitList`.
- Sigue diferida la entrega asíncrona (`XCPT_ASYNC_PROCESS_TERMINATE`).
  Desviación: os2sel4 termina los demás hilos sin aviso (D-106).

### 5. Excepciones de señal (D-301, D-304)

| Elemento | Clasificación |
| --- | --- |
| Ordinales 378 y 418 | [DOC] verificados en el chat el 1 de diciembre de 2026 (D-04) con un lector propio de los registros IMPDEF de `os2386.lib` (SHA-256 `60cb80db…bc4f1a3`): `DosSetSignalExceptionFocus` @378 y `DosAcknowledgeSignalException` @418, de `DOSCALLS` |
| Firmas, `SIG_UNSETFOCUS` 0, `SIG_SETFOCUS` 1, `pulTimes`, lista de retornos | [DOC] `cp1.inf` `toc:1755` a `toc:1760` y `toc:36` a `toc:41` |
| Foco del grupo de pantallas | [DOC] `toc:1760`; os2sel4 tiene una sola sesión [PROV] |

Tabla de resultados (D-304; `SENALES`, corrida `2026-12-01b`). «Sin
escribir» significa que `*pulTimes` no cambia.

| Llamada | Resultado | Clasificación |
| --- | --- | --- |
| 378 `SIG_UNSETFOCUS` con el contador en 0 | 300, sin escribir | [OBS] |
| 378 `SIG_SETFOCUS` / `SIG_UNSETFOCUS` | 0; sube o baja el contador del proceso y lo escribe | [OBS] |
| 378 `flag` = 2 | 1, sin escribir ni cambiar el contador | [OBS] |
| 378 `flag` distinto de 0, 1 y 2 | 1 | [INF] generalización de `flag` = 2 |
| 378 `SIG_SETFOCUS` número 65536 | 650, sin escribir; la anterior deja 0xFFFF | [OBS]; máximo 65535 [INF] |
| 378 `pulTimes` nulo con `SIG_SETFOCUS` | 0xC0000005 de escritura (`on_bad_pointer` = excepción) | [OBS] |
| 378 `pulTimes` nulo con `SIG_UNSETFOCUS` y el contador en 0 | 300, sin excepción: el estado se valida antes que el puntero | [OBS] |
| 378 en una aplicación PM (303) | No se implementa: os2sel4 no tiene PM | [DOC] `toc:1760` |
| 418 con 1, 3 y 4 | 0, con foco y sin él | [OBS] |
| 418 con 0, 2, 5 y 0xFFFFFFFF | 209 | [OBS] |
| 418 con otros valores | 209 | [INF] |

Siguen [DESC], sin ampliar R0: si el contador sube antes de la falla con
`pulTimes` nulo, y 418 con una señal pendiente. La entrega de `XCPT_SIGNAL`
sigue diferida (D-106): ninguna señal se produce, y se documenta como
desviación. Ningún retorno es incondicional.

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
| Instrucción inválida (UD2) | 0xC000001C, sin parámetros | — | [OBS `ILEGAL`]; [DOC] `toc:845` |
| Instrucción privilegiada (HLT en el anillo 3) | 0xC000009D, sin parámetros | — | [OBS `PRIVILEGIADA`]; [DOC] `toc:846` |
| Otras causas (punto de ruptura, FPU, ejecución) | Código de `cp2.inf` | Según `cp2.inf` | [DOC] sin [OBS] |

**D-279 (2), entradas de 16 bits.** Un puntero inválido entrega 0xC0000005
con los valores de la fila que corresponda a su causa [PROV para `VIOCALLS` y
`KBDCALLS`]. `VIOKBDP` (dual de `PUNTERO`, con manejador) da 0xC0000005,
`info0` 8 e `info1` 0x5C [OBS]; qué selector es 0x5C es [DESC]. Corre en
os2sel4 cuando estén 354 y 355 (R1). No se extiende a otras causas sin
evidencia.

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

## Resultado de R0 (cerrada el 1 de diciembre de 2026)

Informe: `docs/investigacion/h7b/2026-12-01/README.md` (`791af1b`). Corridas:
`docs/investigacion/s0/2026-12-01b/` y `2026-12-01c/`. `scripts/ci.sh --run`
en verde sobre `44d072e`, con la VM de ArcaOS en pausa (D-293). Fila de
fuentes agregada a `docs/fuentes.md`; corregido `toc:823` → `toc:857` en el
informe de R0 de H7. Revisado en el chat el 1 de diciembre de 2026 contra las
salidas versionadas. Decisiones: D-303, D-304 y D-305. Lo que resolvió está
en las secciones 3 a 6; lo pendiente, en «Verificado, inferido y
desconocido».

## Rondas

| Ronda | Contenido |
| --- | --- |
| R0 | Hecha (sección anterior) |
| R1 | **Hecha** (`4578fbe`, `b7f88d9`). DOSCALLS: 354 y 355; despachador con su registro propio, `EH_NESTED_CALL`, la regla de orden y las validaciones de D-305; 356 con su armado de registros; 357 con desenrollado y salida; operaciones privadas de fin de cadena y de continuación; pasos 1 a 4 de la terminación de la sección 4 **solo para excepciones sin resolver**, con el control de reentrada; envoltorio local de `DosExit` (234) solo para la reentrada (decisión de implementación 1 de R1); pruebas propias por API. La ruta normal de `DosExit` no cambia |
| R2 | **Hecha** (`c0b2435`, `b2bcb80`; decisiones de implementación de R2 más abajo). Monitor y `os2`: `os2proc.exception` con respuesta de acción; traducción por causa (D-302); construcción del marco; carga del contexto; fallas de comunicación (sección 7); `VIOKBDP` en os2sel4 |
| R3 | **Cerrada** (`6ef79df`, `59d8d58`; informe en `docs/investigacion/h7b/2026-12-03-r3-cierre/`; decisiones de R3 más abajo). Primero `DIRECTO` y la `PADRE` completa (`SINMAN_ACC`, `SINMAN_DIV` y `HIJO_BUSCAR`), prueba dual de las decisiones 1 y 4 de R2. Después, la variante dual `DOSEXIT_HILO`, la variante `LISTA` (solo evidencia de ArcaOS) y un **punto de detención** con la interacción con `DosExitList`; después, el aviso en `DosExit` (D-303, 2 y 5), sin entrega asíncrona |
| R4 | **Cerrada** (`7985dfc`, `078d811`; informe en `docs/investigacion/h7b/2026-12-03-r4/`; decisiones de R4 más abajo). 378 y 418 según la tabla de D-304 |
| R5 | **Cerrada** (`c0456da`). Cierre según D-293: `ci.sh --run` en verde sobre `1963605` (`docs/investigacion/h7b/2026-12-03-r5/`) |

## Decisiones de implementación de R1 (aprobadas el 1 de diciembre de 2026)

### 1. Envoltorio local de `DosExit` (234) para la reentrada (D-303, 4)

Problema: la exportación 234 apunta directamente al stub remoto de
`DosExit`, así que DOSCALLS no ve un `DosExit` llamado desde un manejador
durante el aviso de terminación. Opción descartada: diferir la reentrada a R3
con una desviación (un `DosExit` dentro del aviso terminaría con `TC_EXIT` y
su código), que contradiría lo observado en `hijo_nocont`.

1. **Ruta normal sin cambios.** La exportación 234 apunta a una función de
   DOSCALLS que consulta el estado de terminación del hilo. Sin terminación en
   curso, salta al stub remoto generado conservando exactamente su ABI
   (registros, pila y convención) y su comportamiento, incluidos la ruta hacia
   `os2proc.exit` y el hook `monitor.ldt_exit`. El stub remoto se sigue
   generando igual.
2. **`stubgen` acotado.** Solo admite el envoltorio declarado explícitamente
   para `DosExit` (234) en `api/doscalls.toml`; no es un mecanismo general de
   interceptores. Pruebas negativas: un envoltorio en otra API falla, y uno
   sin stub remoto también.
3. **Estado de terminación por hilo**, fijado en la primera entrada con la
   causa y los `RESULTCODES`. Una vez iniciada la terminación, los
   `RESULTCODES` originales se conservan, y ninguna llamada posterior
   reinicia la terminación ni genera avisos sin límite:
   - primer `DosExit` dentro del aviso: segundo aviso (banderas 0x11),
     `XCPT_UNWIND` (banderas 6) y terminación con los códigos guardados
     [OBS `hijo_nocont`];
   - `DosExit` dentro del segundo aviso: sin más avisos; termina con los
     códigos guardados [PROV];
   - `DosExit(EXIT_THREAD)` dentro del aviso: igual que `EXIT_PROCESS`
     [PROV, no observado].
4. **Fuera de alcance de R1:** la entrega del aviso en un `DosExit` normal
   sigue reservada a R3 (D-303, 5), después de `DOSEXIT_HILO` y `LISTA`.
5. **Pruebas exigidas:** comparación dual de `NOCONT_HIJO`, y no regresión de
   `DosExit` y de S13 (rutinas de terminación, `DLLTERM`) **sin modificar sus
   expectativas**.

### 2. Continuación de `DosRaiseException` (356) por el monitor (D-297, D-299)

Con `XCPT_CONTINUE_EXECUTION`, el contexto es el del llamador, sin falla de
hardware. Se usa la misma operación privada que R2 usará para las fallas de
hardware: R1 la implementa y la prueba. Opción descartada: restaurar los
registros con código propio de DOSCALLS (`POPAD`, carga de segmentos, `IRETD`).
Crearía una segunda ruta de carga del contexto, y un selector inválido
produciría en el invitado una falla que R1 todavía no entrega.

1. **Operación privada** del rango `0xFFxx` de DOSCALLS, la única de R1 que
   toca el monitor. El monitor lee el `CONTEXTRECORD` con `gen_guest_read`
   (D-86, D-94) y lo carga en el vCPU según `ContextFlags`.
2. **Una sola ruta.** El monitor es el único que restaura un contexto; no
   hay otro mecanismo de restauración en el invitado.
3. **Selectores: se validan y se rechazan.**
   - CS: un descriptor de código del anillo 3;
   - SS: un descriptor de datos escribible del anillo 3;
   - DS, ES, FS y GS: un descriptor válido del anillo 3 o el selector nulo
     donde corresponda (GS en 0 es lo observado en `PILA`).

   Un selector inválido o un `CONTEXTRECORD` ilegible terminan el proceso
   con `TC_EXCEPTION` y el `codeResult` de la excepción original [PROV,
   D-299]. Son los **únicos** motivos de rechazo.
4. **EFLAGS: se normaliza y nunca provoca un rechazo**, como hace el
   procesador con `POPF` o `IRET` en el anillo 3 [PROPIA].
   - Bits que toma del contexto: CF, PF, AF, ZF, SF, DF, OF, AC e ID.
   - Bits que **conservan el valor actual del vCPU** (no se ponen en cero):
     TF, IF, IOPL, NT, RF, VM, VIF, VIP y los reservados.
   - IF: en el modelo de ejecución vigente el invitado corre con IF en 1
     (RFLAGS inicial `0x202`, `monitor/vmcs.c`; con IOPL en 0, el anillo 3
     no puede cambiarlo), así que conservarlo lo deja en 1.
   - TF se conserva [PROV] hasta que R2 entregue el paso a paso; NT se
     conserva para no habilitar el retorno de tarea.
   - Las máscaras se derivan de constantes con nombre, no de números
     escritos a mano.
5. **Actualización atómica.** El monitor (a) lee el `CONTEXTRECORD`
   completo, (b) valida todos los campos que pide `ContextFlags`, (c)
   construye el estado resultante y (d) lo aplica al vCPU solo si todas las
   comprobaciones pasaron. Un rechazo no deja ninguna combinación parcial de
   registros nuevos y antiguos.
6. **`ContextFlags`:** R1 carga las partes de control, enteros y segmentos
   (los bits de `bsexcpt.h` que dan el 7 observado). El bit de punto flotante,
   si viene puesto, no se carga en R1 [PROV]. Se documenta y se prueba.
7. **Punto de retorno de 356 y convención `_System`.** El contexto que arma
   `DosRaiseException` lleva, como EIP, la dirección de retorno al llamador y,
   como ESP, el que tiene el llamador justo después del retorno: la limpieza
   de los argumentos queda a cargo del llamador. EAX = 0 [OBS: «vuelve con
   0»]; EBX, ESI, EDI y EBP con los valores del llamador. Así, continuar
   equivale a un retorno normal de la API. Que `ExceptionAddress` sea igual al
   EIP del contexto es [OBS]; qué dirección exacta usa ArcaOS es [DESC]; la
   elección es [PROPIA].
8. **Sin superficie adicional de autoridad.** La operación solo puede cargar
   registros del propio hilo y nunca un estado de privilegio superior. Por eso
   no se exige un despacho activo para llamarla; la validación y la
   normalización de (3) a (5) son obligatorias en todos los casos.
9. **Pruebas:** continuación de `CADENA` y de `ANIDADA` (comparación dual);
   comprobación de que, tras continuar 356, ESP y los registros
   preservados por `_System` coinciden con los de antes de la llamada.
   Pruebas negativas de **rechazo** (el proceso termina y el vCPU no cambia):
   CS de anillo 0, SS de solo lectura, un selector inexistente y un
   `CONTEXTRECORD` ilegible. Pruebas de **normalización** (el proceso
   sigue): un contexto con IOPL 3, VM, TF, NT y reservados encendidos se
   aplica con esos bits en su valor anterior, y DF y los bits aritméticos sí
   cambian.

### 3. Ajustes aprobados durante R1

1. **`test/lx/test_lx.c`:** la entrada 234 se comprueba contra el offset de
   `dos_exit_envoltorio` del mapa de wlink. Que el envoltorio salte al stub de
   `DosExit` se comprueba con el mismo artefacto. La estabilidad del offset de
   235 solo prueba que la disposición no se movió; la existencia y el
   funcionamiento del stub los cubren la generación y las pruebas de
   comportamiento de `DosExit`.
2. **Selectores de la LDT en un `CONTEXTRECORD`:** se rechazan en R1 [PROV].
   `ldt_leer` conserva un solo lector (A8.2, D-279, 1). **Criterio para R2:**
   primero se evalúa reutilizar el mecanismo autorizado de
   `gen_monitor_ptr16`, o extraer de él una operación común que conserve la
   lectura atómica de descriptores. Solo si eso no es adecuado se autoriza un
   lector nuevo y explícito, con sus invariantes y pruebas y la enmienda de
   A8.2 y D-279 (1). No se duplica lógica delicada.
3. **GDT:** se valida con `gdt_entrada(indice, tib)`, función pura de
   `monitor/gdt.c` que también usa `gdt_llenar`, sin leer la ventana (A8.1 sin
   cambios). El tib es el del hilo cuyo contexto se valida, guardado en un
   solo punto al prepararlo. Límite de la prueba: una ranura reutilizada
   recibe el mismo TID y el tib depende del TID, así que la prueba de
   reutilización no puede distinguir dos valores distintos en la misma
   ranura.

### 4. Decisiones del agente en R1, confirmadas (informe `docs/investigacion/h7b/2026-12-01-r1/README.md`, sección 4.2)

1. **Retornos de un manejador:** todo valor distinto de
   `XCPT_CONTINUE_EXECUTION` cuenta como `XCPT_CONTINUE_SEARCH` [PROPIA].
   `XCPT_CONTINUE_STOP` (0x00716668) es «excepción atendida por el depurador
   (vía `DosDebug`)» (`sg244640.inf`, `toc:240`). En `cp2.inf` solo aparece
   en `DosDebug` (`toc:669`, `toc:705`). No se agrega una sonda.
2. **Reemplazada por la decisión 5 de R3.** `DosUnwindException` hacia un
   registro ausente: devuelve 1 sin llamar
   a ningún manejador [PROV; `cp1.inf` `toc:1934` lista el 1]. Se observa en
   ArcaOS solo si R2 vuelve a compilar y correr `EXCEPCIONES` por otro
   motivo. No se abre una corrida solo para esto.
3. **`DosExit` durante el desenrollado de salida:** cuenta como una
   reentrada, con el **mismo contador** que la del aviso [PROV]. Cota global
   de una terminación: como máximo dos avisos y dos desenrollados. Cualquier
   `DosExit` posterior termina en el acto con los códigos guardados.
4. **Registro inválido o fuera de orden durante el aviso o el desenrollado de
   salida:** detiene ese recorrido y el fin conserva los códigos de la
   primera causa [PROV]. Aplicar ahí el fin silencioso de `DESORDEN`
   (`TC_EXIT`, 0) contradiría D-303 (3).
5. **`DosUnwindException(0)`:** termina el hilo por el stub de `DosExit`, sin
   el aviso [OBS `UNWIND0`]. Con una terminación ya en curso en el hilo,
   respeta los `RESULTCODES` guardados y la cota de (3) [PROV]. R3 lo revisa
   con `DOSEXIT_HILO`.

**Para R3:** el retorno de la entrada del EXE (`trampolin.asm`, ruta de
`DOS_EXIT_STUB`) llama al stub de `DosExit` sin pasar por el envoltorio. Si
el retorno de la entrada recibe el aviso en ArcaOS, no está observado: R3
agrega el caso a sus variantes duales antes de cambiar `DosExit`.

## Decisiones de implementación de R2 (aprobadas el 2 de diciembre de 2026)

Informe: `docs/investigacion/h7b/2026-12-02-r2/README.md` (`b2bcb80`).
Código: `c0b2435`. `scripts/ci.sh --run` en verde en el cuarto intento,
con la VM de ArcaOS en pausa. Los tres intentos fallidos están versionados
en `docs/investigacion/h7b/2026-12-02-r2/os2sel4/ci-intento1.txt` a
`ci-intento3.txt` (D-293).

### 1. Aprobadas durante R2

1. **Continuación con selectores de la LDT:** sigue rechazada [PROV].
   `PILA16_ENTREGA` lo comprueba.
2. **Pila de 16 bits:** el marco se ubica y se valida solo con las partes
   ocultas de SS del VMCS (base, límite y derechos de acceso), sin leer la
   LDT. `ldt_leer` conserva un solo lector (A8.2, D-279 (1)).
3. **Continuación en 16 bits:** pendiente obligatorio. La forma prevista es
   `descriptor_ldt`.

### 2. Decisiones del agente en R2, confirmadas (informe, sección 4.2)

1. **Cadena vacía:** con `tib_pexchain` en `END_OF_CHAIN`, `os2` responde
   terminar sin entregar, con el fin de antes de H7b y el número traducido
   [PROPIA]. `DIRECTO` la prueba en R3.
2. **Falla en código de 16 bits:** el manejador corre con CS, SS, DS y ES
   planos y FS en el TIB del hilo; el contexto conserva los valores de la
   falla [PROPIA].
3. **TF en 0** al entrar a `DOS_XCPT_ENTRY` [PROPIA].
4. **Causas sin número** (#XM, #AC y los `kind` 3 a 5): el proceso termina
   sin entrega y con `codeResult` 0 [PROV]. `SINMAN_ACC` y `SINMAN_DIV` de
   `PADRE` prueban en R3 el fin sin manejador.
   **#MF no es una causa sin número:** tiene los códigos documentados
   `XCPT_FLOAT_*` (`bsexcpt.h`, líneas 153–159: 0xC0000094 a 0xC000009A;
   `cp2.inf` desde `toc:838`). Está pendiente su traducción a partir de la
   palabra de estado de la FPU. Hasta entonces, #MF termina sin entrega.
5. **`XCPT_BREAKPOINT`** usa el valor de `bsexcpt.h` (0xC000009F), no el
   0xC0000006 de `cp2.inf` (`toc:835`). Ninguna variante de `EXCEPCIONES`
   ejecuta INT 3 en ArcaOS (verificado en `test/s0/excepciones/` el 2 de
   diciembre de 2026), así que se agrega una variante dual.
6. **COM2 de una falla que termina:** sin línea propia de `os2`. La línea
   «os2: fin … motivo=excepcion» lleva el número traducido de la excepción
   en esa misma línea (`numero=`), sin crear una línea nueva.

### 3. Fuera de R3

La entrega del `#SS` de un marco de 16 bits a un manejador y la
continuación con selectores de la LDT siguen pendientes. R3 no se amplía
para resolverlas.

## Decisiones de implementación de R3 (aprobadas el 3 de diciembre de 2026)

Informe del punto de detención: `docs/investigacion/h7b/2026-12-03-r3/README.md`
(`488e91d`). Corrida de ArcaOS: `docs/investigacion/s0/2026-12-03/` (`1781b63`).

1. **Aviso en toda salida del hilo que sale,** en DOSCALLS (precisión de
   D-303, 2) [OBS, siete casos]. `DOS_EXIT_STUB` y `DOS_THREAD_EXIT` pasan por
   el envoltorio de 234. Con la cadena vacía se llama al stub sin cambios. La
   reentrada en una salida normal conserva la acción y el código de la primera
   causa [PROV].
2. **Estado por TID:** se limpia al empezar cada hilo y al reiniciar el hilo 1
   [PROPIA]. El reinicio deja `fs:[0]` en `END_OF_CHAIN`: [OBS] para
   `DosExitList`, [INF] para `TERMINSTANCE`.
3. **Aviso asíncrono a los demás hilos:** fuera de H7b. `reglas.txt` excluye
   sus llamadas solo en `DOSEXIT_HILO` (D-106; D-303, 6).
4. **`LISTA`:** solo evidencia de ArcaOS. Su comparación queda para la spec de
   `DosExitList`.
5. **`DosUnwindException` hacia un registro ausente:** termina el proceso [OBS
   `DESENR_AUSENTE`] con `TC_EXCEPTION` [INF] y 0x26, sin llamar al manejador
   [PROV]. Reemplaza la decisión 2 de la sección 4 de R1.
6. **INT 3 e INTO:** el EIP informado es el de la instrucción siguiente. INT 3
   es [OBS]; INTO, [INF].

**Pendiente: variante `HIJO_DESENR_AUSENTE`** de `EXCEPCIONES`, para confirmar
los `RESULTCODES` y si el manejador recibe alguna llamada (debe escribir cada
una en el momento). Se agrega la próxima vez que `EXCEPCIONES.EXE` cambie por
otra razón; no se abre una corrida solo para esto.

**Pendiente: variante `SALIDA_ESCALA`** de `EXCEPCIONES`: `EXIT_THREAD` de un
hilo como primera causa y `DosExit(EXIT_PROCESS)` de su manejador dentro del
aviso, con otro hilo vivo, para observar si ArcaOS termina el proceso. Hasta
tener esa evidencia, os2sel4 conserva la primera acción y termina solo el hilo
[PROV]. Como la anterior, espera a que el binario cambie por otra razón.

**Pendiente: variante `PNULO1_CONTADOR`** de `SENALES`: `pulTimes` nulo con
`SIG_SETFOCUS` bajo un manejador que continúe la ejecución y, después, una
llamada con `SIG_UNSETFOCUS` y un puntero válido. Un 300 indicaría que ArcaOS no
subió el contador antes de la falla; un 0, que sí. Hasta entonces, que os2sel4
lo suba es [PROV] (decisión 2 de R4). Espera a que `SENALES` cambie por otra
razón.

## Decisiones de implementación de R4 (aprobadas con el cierre de R4)

1. **378 es local y su estado, remoto** [PROPIA]. ArcaOS valida el estado antes
   que `pulTimes` [OBS `PNULO0`: 300 con el puntero nulo], y el despacho
   generado comprueba los punteros antes de la operación. La función local
   llama a la operación privada y escribe `*pulTimes` solo con resultado 0. No
   cambia `stubgen`.
2. **Puntero no escribible con resultado 0:** falla la escritura y se entrega
   como cualquier falla del hardware [OBS `PNULO1`: 0xC0000005, 2 y 0]. El
   contador ya cambió [PROV; en ArcaOS es DESC, D-304].
3. **`ExceptionAddress` de esa falla:** es la instrucción de DOSCALLS que
   escribe. En ArcaOS es la dirección de retorno de la llamada a 378 [OBS
   `PNULO1`]. La diferencia se registra y no se compara (`docs/fuentes.md`,
   «Dirección de la excepción por un puntero inválido de una API»).

## Pendientes al cerrar H7b

La lista completa, con 18 puntos, está en la sección 4 de
`docs/investigacion/h7b/2026-12-03-r5/README.md`. Todos quedan fuera de H7b.
Incluye como deuda explícita las salvedades de los criterios 3 y 4:

1. las constantes copiadas en `scripts/h7b_comprobar.py`; propuesta: que
   `stubgen` genere un módulo de constantes para los comprobadores;
2. la ausencia de ciclos de IPC en `os2proc_exception`, verificada solo por
   revisión manual, el 3 de diciembre de 2026 sobre `1963605`;
3. el error de seL4 durante el informe de una falla (D-92 y sección 7), sin
   prueba, pendiente de inyección de fallas en una compilación de prueba del
   monitor.

Las incidencias I-1 e I-2 de `docs/incidencias.md` siguen abiertas.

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
5. `DosExit` sin cambios hasta el punto de detención de R3; prueba de no
   regresión de S13 (rutinas de terminación) en cada ronda.
6. Terminación: los `RESULTCODES` de la primera causa se conservan; pruebas
   de reentrada (un `DosExit` en el aviso y otro en el segundo aviso) sin
   bucles.
7. El mapa y el código distinguen los valores probados de 378 y 418 de sus
   generalizaciones [INF] (D-304).
8. 378 y 418 sin retornos incondicionales; cada código de retorno con su
   caso observado.
9. Cierre de cada ronda con `scripts/ci.sh --run` completo y en verde, y la
   evidencia versionada (D-293). La VM de ArcaOS en pausa antes de cada
   corrida en B (`VMState="paused"`).

## Riesgos y preguntas abiertas

- El aviso en `DosExit` toca S13 (D-250): resuelto en R3. El orden respecto
  de `DosExitList` está observado y la regresión de S13 pasa sin cambiar sus
  expectativas.
- La carga de contexto desde el invitado abre una superficie nueva en el
  monitor: validación estricta de selectores y de EFLAGS.
- La terminación silenciosa de `DESORDEN` (`TC_EXIT`, 0) no se distingue de
  una salida normal para el padre; es lo observado.
- El foco de señales depende del «grupo de pantallas»; os2sel4 tiene una
  sola sesión [PROV].
- CI intermitente, ajeno a H7b: el servidor de tiempo no vio la interrupción
  del temporizador durante el arranque (`test-h7` en el primer intento de R1,
  versionado en `docs/investigacion/h7b/2026-12-01-r1/os2sel4/ci-intento1.txt`;
  antes, en `test-s10n`). Se vigila junto con el pendiente del temporizador en
  B. Una ronda cierra solo con una corrida completa en verde (D-293), y cada
  repetición se versiona. Volvió a aparecer en el tercer intento de R2
  (`test-s11n`, `docs/investigacion/h7b/2026-12-02-r2/os2sel4/ci-intento3.txt`).
  Corrección acotada de la sonda, fuera de H7b, el 2 de diciembre de 2026
  (`servers/time/README.md`). Su causa es una hipótesis: una corrida en
  verde no prueba que el fallo desapareció.
  Incidencia I-1 de `docs/incidencias.md`. La I-2, la espera del transmisor de
  la consola, apareció en los dos primeros intentos de R4 y también está fuera
  de H7b.

## Verificado, inferido y desconocido

- **Verificado:** los ordinales 354 a 357, 378 y 418 en `os2386.lib`; los
  nodos de IBM citados; la ausencia de ciclos en la ruta vigente de
  `os2proc.exception`; `tib_pexchain` inicial en −1; las observaciones de R0
  de H7 (sección 5.5) y de R0 de H7b, revisadas en el chat contra las
  salidas versionadas.
- **Inferido:** la regla de `codeResult` (16 bits bajos); que CMD.EXE dé 99
  a toda terminación por excepción; que el despachador de ArcaOS inserte un
  registro propio; las generalizaciones de 378 y 418 (D-304); el máximo de
  65535 del contador de foco.
- **Desconocido:** el contenido de `pDespachador`; por qué `DESORDEN`
  termina con 0 y 0; si `EH_STACK_INVALID` se usa; qué pasa con un registro
  inaccesible o fuera de la pila; por qué el aviso asíncrono llega a veces con
  `EH_NESTED_CALL`; si el manejador recibe alguna llamada en
  `DESENR_AUSENTE`; la reentrada en una salida normal; un tercer `DosExit` en
  la terminación; si
  378 sube el contador antes de fallar con `pulTimes` nulo; 418 con una señal
  pendiente; qué selector es el 0x5C de `VIOKBDP`.

