# H7b R0: evidencia de excepciones y señales en ArcaOS

**Necesito que decidas P4 (D-300), que apruebes la tabla de errores de 378 y
418 y que decidas qué hacer con la cadena fuera de orden (sección 4.3).** Las
tres decisiones van antes de R1. No empecé R1.

**Resumen.**
- Las cuatro variantes de P4 sostienen la lectura (b): ArcaOS termina el proceso con `TC_EXCEPTION` y el código original, y avisa a la cadena con `XCPT_PROCESS_TERMINATE`, el mismo aviso que da `DosExit`.
- El errorlevel 99 lo pone CMD.EXE a todo proceso terminado por una excepción. No es el código del proceso. `SENALES` fija un código de retorno observado para cada caso de 378 y 418.
- Hallazgo no previsto: una cadena fuera del orden de la pila termina el proceso en silencio con `RESULTCODES` 0 y 0. Contradice la regla provisional que la spec da a «registro fuera de la pila».

Spec H7b, R0 (borrador en revisión; D-297 a D-302). Commits de la ronda:
`201538c` (sondas), `68eeddc` (primera corrida), `cdd85a0` (corrección de
`QUITAR_MEDIO` y variante `DESORDEN`), `44d072e` (segunda corrida) y el commit
de este informe. No se tocaron DOSCALLS, el monitor, `servers/os2`, la IDL,
`api/*.toml` ni `stubgen`.

## 1. Decisiones que necesito

### 1.1 P4: `NOCONT`, `DosExit` y `XCPT_PROCESS_TERMINATE` (D-300)

- **Opción A (recomendada): adoptar la lectura (b) con una sola ruta de
  terminación.** Si la cadena no resuelve la excepción, el proceso termina
  con `TC_EXCEPTION` y los 16 bits bajos del número original. Esto cubre el
  fin de la cadena y también `XCPT_CONTINUE_EXECUTION` ante una no
  continuable. Antes de terminar, la cadena recibe `XCPT_PROCESS_TERMINATE`
  con banderas 1 y después el desenrollado de salida. `DosExit` entrega el
  mismo aviso al hilo que lo llama. La razón principal es que un solo
  mecanismo explica las tres rutas observadas. El costo es que toca la
  terminación de S13 (D-250), como anticipa la spec.
- **Opción B: lectura (b) sin el aviso en `DosExit`.** Se implementa la
  terminación con `TC_EXCEPTION` y su `codeResult`. El aviso se entrega solo
  en la terminación por excepción. `DosExit` no cambia y S13 no se toca. La
  ausencia del aviso en `DosExit` queda documentada como desviación.
- **Opción C: lectura (a), reemplazo de la no continuable.** No la
  recomiendo. La evidencia no la sostiene, porque el mismo aviso aparece
  donde no hubo nada que reemplazar (`BUSCAR`, sección 3.1).

Detalle y clasificación en la sección 3.1.

### 1.2 Tabla de errores de 378 y 418 (D-301)

Necesito que apruebes la tabla de la sección 3.3 como la lista de casos con
su código. Cada código de retorno tiene su caso observado. El 303 no se
observó: según `cp1.inf` `toc:1760`, solo lo recibe una aplicación PM. Si
se aprueba, 303 queda sin caso en os2sel4, que no tiene PM.

### 1.3 Cadena fuera del orden de la pila (nuevo)

ArcaOS terminó el proceso en silencio cuando el segundo registro de la
cadena estaba en una dirección más baja que el primero (sección 4.3). La
spec marca como [PROV] que un marco que no se puede escribir termina con
`TC_EXCEPTION` y el código original. También pide una prueba negativa de
«registro fuera de la pila», con `XCPT_BAD_STACK` comprobado por el
despachador.

- **Opción 1 (recomendada): registrar lo observado como [OBS] y dejar la
  regla del despachador para R1 con esta evidencia.** La razón es que es un
  caso distinto del marco no escribible y que ahora tiene corrida.
- **Opción 2:** mantener `XCPT_BAD_STACK` como en la spec y documentar la
  diferencia con ArcaOS.

## 2. Qué se corrió

- **Corrida 1** (`docs/investigacion/s0/2026-12-01b/`, binarios de
  `201538c`): `S0 EXCEPCIONES SENALES VIOKBDP` en ArcaOS 20.45, sesión en
  ventana. Produjo 28 salidas.
- **Corrida 2** (`docs/investigacion/s0/2026-12-01c/`, binario de
  `cdd85a0`): `S0 EXCEPCIONES`. Produjo 25 salidas. Entre las dos corridas
  solo difieren `QUITAR_MEDIO`, `PADRE` y la variante nueva `DESORDEN`. Las
  otras 22 salidas son idénticas, incluidas las distancias de `PILA`.
- Las 15 variantes de H7 R0 dan exactamente las mismas líneas que el 24 de
  noviembre de 2026. `PADRE` solo agrega las líneas de los hijos nuevos.
- Los SHA-256 de cada binario están en el `RECOLECCION.txt` de cada carpeta,
  con una copia en `binarios/` (D-293). Las copias de la carpeta compartida
  son idénticas byte a byte a las compiladas de cada commit.
- **`QUITAR_MEDIO` de la corrida 1 tuvo un defecto de la sonda.** Registré
  los tres registros con el exterior en la dirección más baja. El
  `DosRaiseException` posterior terminó el proceso sin escribir nada. La
  corrida 2 corrige el orden (`cdd85a0`) y agrega `DESORDEN`, que reproduce
  ese orden a propósito.
- **`lib/s0.h` no se tocó.** Al agregarle las declaraciones de 378 y 418,
  Open Watcom reordenó los datos estáticos de otros 19 binarios de `out/s0/` que no las usan. Por
  ejemplo, en `archivos.o` el símbolo `_repeticiones` pasó de 0x3CC a 0x2BC
  (comparado con `wdis`). Sus binarios habrían dejado de ser los que
  corrieron en ArcaOS (D-293). Las declaraciones están en `senales.c`. Con
  esto, `VIOKBD.EXE`, `VIOKBDD.EXE` y el resto de `out/s0/` son idénticos a
  los de HEAD; cambian solo `EXCEPCIONES.EXE` y los binarios nuevos.

## 3. Resultados por variante

Las salidas citadas son de la corrida 2, salvo `SENALES` y `VIOKBDP`, que
son de la corrida 1. Los nombres de las excepciones son los de `bsexcpt.h`;
la sonda los escribe desde esas constantes.

### 3.1 Terminación: `BUSCAR`, `DOSEXIT`, `NOCONT_HIJO`, `DIRECTO`

| Variante | Llamadas que recibe el manejador | Fin |
| --- | --- | --- |
| `BUSCAR` (acceso en 0x10; el manejador siempre devuelve `CONTINUE_SEARCH`) | 1: `ACCESS_VIOLATION`, banderas 0. 2: `PROCESS_TERMINATE`, banderas 1. 3: `UNWIND`, banderas 0x16 | errorlevel 99, SYS1808 con código 0005; como hijo, `terminate` 4 y `result` 5 |
| `DOSEXIT` (`DosExit(EXIT_PROCESS, 42)`) | 1: `PROCESS_TERMINATE`, banderas 1. 2: `UNWIND`, banderas 0x16 | errorlevel 42; como hijo, `terminate` 0 y `result` 42 |
| `NOCONT_HIJO` (continúa la primera; `DosExit(98)` en la segunda) | 1: 0xE0001234, banderas 1. 2: `PROCESS_TERMINATE`, banderas 1. 3: `PROCESS_TERMINATE`, banderas 0x11. 4: `UNWIND`, banderas 6 | `terminate` 4 y `result` 4660 |
| `DIRECTO` (escritura en 0x10, sin manejador) | Ninguna | errorlevel 99, SYS1808 con código 0005 |
| `DIRECTO_USR` (0xE0001234, sin manejador) | Ninguna | errorlevel 99, SYS1808 con código 1234 |

En todas las llamadas de `UNWIND`, `ContextFlags` es 3 y
`NestedExceptionReportRecord` apunta a un registro con `PROCESS_TERMINATE`.
El bit 0x10 es `EH_NESTED_CALL` y el 0x6 es `EH_UNWINDING` con
`EH_EXIT_UNWIND`. El aviso `PROCESS_TERMINATE` no trae parámetros y tiene
`ContextFlags` 7.

- **[OBS] `DosExit` entrega `XCPT_PROCESS_TERMINATE`** al hilo que llama,
  con banderas 1 (`EH_NONCONTINUABLE`) y sin parámetros. Después llega el
  desenrollado de salida. Coincide con [DOC] `cp2.inf` `toc:858`.
- **[OBS] El mismo aviso llega cuando ningún manejador resuelve** una falla
  (`BUSCAR`) y cuando un manejador continúa una no continuable (`NOCONT`,
  `NOCONT_HIJO`). En los dos casos tiene el mismo número, las mismas
  banderas y el mismo `ContextFlags`, y `ExceptionAddress` es igual al EIP
  del contexto. En `DOSEXIT` no es igual. `XCPT_NONCONTINUABLE_EXCEPTION`
  (0xC0000024) no apareció en ninguna variante. Difiere de [DOC] `toc:857`.
- **[INF] Lectura (b) de `NOCONT`.** Continuar una no continuable se trata
  igual que una excepción sin manejador. La terminación da `terminate` 4 y
  el código original (4660 en `NOCONT_HIJO`, igual que `SINMAN_NOCONT`), y
  el aviso es el de toda terminación. Es una inferencia: la sonda ve la
  secuencia de llamadas, no el mecanismo interno.
- **[OBS] Un `DosExit` dentro del manejador del aviso no cambia el
  resultado.** En `NOCONT_HIJO`, `DosExit(EXIT_PROCESS, 98)` dentro del
  aviso produjo un segundo `PROCESS_TERMINATE` con banderas 0x11. Aun así,
  los `RESULTCODES` quedaron en 4 y 4660.
- **[OBS] Causa del errorlevel 99.** CMD.EXE dio errorlevel 99 en `DIRECTO`,
  donde `result` es 5, y en `DIRECTO_USR`, donde es 4660. También en `NOCONT`
  y `BUSCAR`. **[INF]** CMD.EXE pone 99 a todo proceso terminado con
  `TC_EXCEPTION`, sin importar `codeResult`. El 98 que pidió el manejador
  en `NOCONT` nunca fue el resultado. **Consecuencia para S0:** el 99 de
  CMD coincide con `S0_XCPT_SALIDA` (99), el código con que el manejador de
  `lib/xcpt.c` termina las sondas. Un «errorlevel=99» en una salida de S0 no
  distingue los dos casos por sí solo; lo distinguen las líneas `xcpt=`.
- **[INF] Regla de `codeResult`.** Se confirma con seis casos de
  `TC_EXCEPTION`: 5 (dos veces), 4660 (tres veces) y 155. Sigue sin texto de
  IBM.

### 3.2 Manejador: `PILA`, `ANIDADA`, `QUITAR_MEDIO`, `ILEGAL`, `PRIVILEGIADA`

**`PILA`** (lectura en 0x10 con DF en 1; valores informativos que no se
comparan):

| Dato | Valor |
| --- | --- |
| `pReport` respecto del ESP de la falla | 340 bytes por debajo |
| `pContext` | 304 bytes por debajo |
| `pRegistro` | 8 bytes por encima (está en el marco de quien registró) |
| `pDispatcherContext` | 656 bytes por debajo |
| ESP al entrar al manejador | 788 bytes por debajo |
| ESP mod 4 y mod 16 | 0 y 4 |
| DF al entrar y DF del contexto | 1 y 1 |
| CS, DS, ES, SS, FS, GS al entrar | 0x5B, 0x53, 0x53, 0x53, 0x150B, 0; los seis iguales a los del contexto |
| Primeros cuatro ULONG de `pDispatcherContext` | 0, 0x00037FB0, 0x00037E40, 0x1FFC9D7C |

- **[OBS] ArcaOS no limpia DF.** El manejador recibe EFLAGS.DF tal como
  estaba en la falla. **[OBS]** Los registros de segmento son los de la
  falla. **[OBS]** ESP está alineado a 4 y no a 16.
- **[OBS] Las distancias fueron iguales en las dos corridas.** Que sean
  estables es [INF]; según la spec son [PROPIA] y no se comparan.
- **[DESC]** El significado de los cuatro ULONG de `pDispatcherContext`.
  Dos parecen direcciones de la pila del hilo y uno una dirección alta; no
  lo interpreto.
- `reglas.txt` excluye de la comparación las distancias, ESP mod 16,
  EFLAGS, los selectores en bruto y las palabras de `pDispatcherContext`.
  Compara DF, ESP mod 4 y las relaciones `*_igual_ctx`.

**`ANIDADA`** (dos manejadores; el interior lee en 0x10 dentro de su primera
llamada):

1. Interior: 0xE0001234, banderas 0.
2. Interior otra vez: `ACCESS_VIOLATION`, banderas 0x10 (`EH_NESTED_CALL`).
3. Exterior: `ACCESS_VIOLATION`, banderas 0. Continúa la falla con ECX
   apuntando a una variable.

La lectura del interior se completa, el interior continúa la excepción
original y `DosRaiseException` vuelve con 0. Hubo tres llamadas.

- **[OBS] coincide con [DOC] `cp2.inf` `toc:820`.** El manejador ya
  llamado recibe `EH_NESTED_CALL`; el de fuera del rango anidado, no.
- **[OBS]** En las tres llamadas, `NestedExceptionReportRecord` es nulo.
  En cambio, en el desenrollado de salida de la sección 3.1 apunta al aviso.
- **[OBS] En todas las llamadas de todas las variantes, `fs:[0]` durante el
  manejador no es ningún registro de la sonda** (clase «otra»). Al volver,
  es el registro que estaba. **[INF]** El despachador de ArcaOS inserta un
  registro propio mientras llama a cada manejador.

**`QUITAR_MEDIO`** (corrida 2; tres registros en el orden de la pila):

- **[OBS]** `DosUnsetExceptionHandler` del registro del medio da 0.
  `fs:[0]` sigue en el tercero, y el `prev_structure` del tercero pasa a
  apuntar al primero: el del medio se desenlaza sin tocar a los demás.
- **[OBS]** Un `DosRaiseException` posterior llega al tercero y al primero,
  no al del medio.
- **[OBS]** Quitar otra vez el del medio da 87. Quitar el tercero deja
  `fs:[0]` en el primero, y quitar el primero lo deja en −1.

**`ILEGAL` y `PRIVILEGIADA`:** UD2 da 0xC000001C y HLT en el anillo 3 da
0xC000009D. Las dos llegan con banderas 0, sin parámetros y con
`ExceptionAddress` igual al EIP. **[OBS] coincide con [DOC]** `cp2.inf`
`toc:845` y `toc:846`.

### 3.3 `SENALES`: tabla de errores de 378 y 418

Antes de cada llamada a 378, el contador de salida vale 0xEEEEEEEE. «No
escrito» significa que la API no lo cambió.

| Caso | APIRET | `*pulTimes` |
| --- | --- | --- |
| `SIG_UNSETFOCUS` con el contador en 0 (al inicio y después de volver a 0) | 300 | No escrito |
| `SIG_SETFOCUS` de 0 a 1 y de 1 a 2 | 0 | 1 y 2 |
| `SIG_UNSETFOCUS` de 2 a 1 y de 1 a 0 | 0 | 1 y 0 |
| `flag` = 2 | 1 | No escrito; el contador no cambió |
| `SIG_SETFOCUS` repetido: llamadas 1 a 65535 | 0 | La última, 65535 (0xFFFF) |
| `SIG_SETFOCUS` número 65536 | 650 | No escrito |
| `SIG_UNSETFOCUS` repetido desde 65535 | 0 en las 65535 llamadas | Termina en 0 |
| `pulTimes` nulo con `SIG_SETFOCUS` (`SENALESP`) | Ninguno: excepción 0xC0000005, `info0` 2 (escritura), `info1` 0 | — |
| `pulTimes` nulo con `SIG_UNSETFOCUS` y el contador en 0 | 300, sin excepción | — |
| 418 con 1, 3 y 4, sin foco y con foco | 0 | — |
| 418 con 0, 2, 5 y 0xFFFFFFFF, sin foco y con foco | 209 | — |

- Todo es [OBS] de la corrida 1. Los códigos están dentro de las listas de
  [DOC] `toc:1758` y `toc:39`.
- **[OBS]** El tope de seguridad de 200000 llamadas no se alcanzó.
- **[INF]** El contador tiene un máximo de 65535.
- **[OBS]** Ninguna confirmación tuvo señal pendiente, porque la sonda no
  produce señales. Confirmar sin señal pendiente da 0 con 1, 3 y 4.
- **[DESC]** Con `pulTimes` nulo y `SIG_SETFOCUS`, no se sabe si el
  contador subió antes de la falla, porque el proceso terminó.
- 303 no se observó (sección 1.2).

### 3.4 `VIOKBDP` (dual de `PUNTERO`, D-302)

- **[OBS]** El binario dual con manejador da lo mismo que `PUNTERO` el
  23 de noviembre de 2026: 0xC0000005, `info0` 8 e `info1` 0x5C. Termina sin
  la línea `fin`, como se previó.
- Correrá en os2sel4 cuando H7b implemente 354 y 355. Era sencillo, así que
  lo hice: es una opción de compilación de `viokbd.c` (`VIOKBD_XCPT`).
- **[DESC]** Si 0x5C es el selector *tiled* del objeto reservado con RPL 0.
  La sonda no escribe la dirección del objeto, así que no lo puedo
  comprobar.

## 4. Diferencias y casos nuevos

### 4.1 [OBS] distinto de [DOC]

`XCPT_NONCONTINUABLE_EXCEPTION` no se entrega (`toc:857`). Se registra la
diferencia, no un error de ArcaOS (D-178).

### 4.2 [DESC] de la spec que quedan resueltos

- El estado al entrar al manejador: DF, segmentos y alineación (sección
  3.2).
- La excepción anidada: las banderas, y `NestedExceptionReportRecord` nulo
  (sección 3.2).
- El errorlevel 99 (sección 3.1).
- Si `DosExit` entrega `XCPT_PROCESS_TERMINATE` (sección 3.1).
- Qué error da cada caso de 378 y 418, salvo 303 (sección 3.3).

### 4.3 [OBS] Cadena fuera del orden de la pila (`DESORDEN`)

Se registraron dos registros con el exterior en la dirección más baja y se
lanzó 0xE0001234.

- **[OBS]** El interior se llamó una vez, con banderas 0, y devolvió
  `CONTINUE_SEARCH`. Después no hubo ninguna llamada más.
- **[OBS]** No apareció `XCPT_BAD_STACK`, ni `PROCESS_TERMINATE`, ni
  SYS1808.
- **[OBS]** El errorlevel fue 0. Como hijo (`HIJO_DESORDEN`), `terminate` 0
  (`TC_EXIT`) y `result` 0.
- La corrida 1 de `QUITAR_MEDIO` terminó igual.
- **[DESC]** Por qué termina así. Tampoco se sabe si `EH_STACK_INVALID`
  llega a algún manejador en otro caso.

## 5. Fuentes

- Fila nueva «Excepciones y señales (Spec H7b, R0)» en `docs/fuentes.md`:
  - `cp2.inf` `toc:857`, `toc:858`, `toc:820`, `toc:845` y `toc:846`;
  - `cp1.inf` `toc:1755` a `toc:1760` y `toc:36` a `toc:41`;
  - los encabezados con sus SHA-256;
  - los ordinales de `os2386.lib` (verificados en el chat; D-301, 1).
- Los nodos se leyeron el 1 de diciembre de 2026 con el MCP `os2-library`
  1.5.0, generación `sha256:d0770d7a…5da`. El texto es «sin verificar» en el
  índice. Los INF no tienen páginas.
- **Plan de E7:** lo pedí después de leer las fuentes, no antes, como pide
  la guía. Salió sin degradar (`mcp_version` 1.5.0, la misma generación),
  con las recetas `verify-api-contract` y `compare-runtime-behavior`. Su
  único resultado documental fue `cp1.inf` `toc:1762`, el ejemplo de
  `DosSetSignalExceptionFocus`, que no aporta datos nuevos.
- **Corrección en `docs/investigacion/h7/2026-11-24/README.md`:** la cita de
  la no continuable pasa de `toc:823` a `toc:857`, con una nota al pie de la
  tabla de la sección 3. La cita de `toc:823` para la interfaz del manejador
  no cambia.
- No usé fuentes secundarias (D-04).

## 6. Verificado, inferido y desconocido

- **Verificado:**
  - todo lo marcado [OBS], con las salidas de
    `docs/investigacion/s0/2026-12-01b/` y `2026-12-01c/`;
  - los SHA-256 de los binarios;
  - que las 15 variantes de H7 R0 no cambiaron;
  - los nodos de IBM citados;
  - que fuera de `EXCEPCIONES.EXE` y los binarios nuevos, `out/s0/` es
    idéntico al de HEAD;
  - `scripts/ci.sh` en verde sobre `201538c`.
- **Inferido:**
  - la lectura (b) de `NOCONT`;
  - que CMD.EXE pone 99 a todo `TC_EXCEPTION`;
  - la regla de `codeResult`;
  - que el despachador inserta un registro propio en `fs:[0]`;
  - el máximo de 65535 del contador de foco.
- **Desconocido:**
  - el contenido de `pDispatcherContext`;
  - por qué una cadena fuera de orden termina con 0 y 0;
  - si `EH_STACK_INVALID` se usa;
  - si 378 con `pulTimes` nulo sube el contador antes de fallar;
  - el significado de `info1` 0x5C en `VIOKBDP`;
  - el caso que da 303 fuera de PM;
  - qué hace 418 con una señal pendiente, porque la entrega de señales está
    diferida (D-106).

## 7. `scripts/ci.sh --run`

- **Verificado:** `scripts/ci.sh --run` terminó en verde el 1 de diciembre
  de 2026 sobre `44d072e`. El árbol de trabajo solo tenía cambios en
  `docs/`.
- Las siete etapas dieron «ok»: las pruebas del host, con 26 de 26 conjuntos
  con ASan y UBSan; los builds de A y de B; el análisis, con 0 hallazgos
  nuevos de `fanalyzer` y de `cppcheck`; la arquitectura; y las corridas en
  A y en B.
- La VM de ArcaOS estaba en pausa antes y después de la corrida
  (`VMState="paused"`, comprobado con `VBoxManage`).
- El resumen está en `os2sel4/ci-resumen.txt`. Los logs completos quedaron
  en `out/ci/`, que no se versiona.
- R0 no cambia código de os2sel4. La corrida confirma que las sondas y la
  biblioteca de S0 no rompieron ninguna imagen.

## 8. Qué sigue

Espero tus decisiones de la sección 1: P4, la tabla de 378 y 418, y la
cadena fuera de orden. Con ellas, actualizo la spec y empiezo R1 solo cuando
la apruebes.
