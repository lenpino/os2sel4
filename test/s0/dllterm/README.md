# DLLTERM (grupo I)

Observa la terminación por proceso de las DLL (`TERMINSTANCE`) en ArcaOS
(Spec S13, R0; D-225). Lo que observa fija, en la revisión de R0, el orden,
el hilo y la pila, el trato de los otros hilos vivos, los casos de excepción
y de fallo en cadena y la conducta ante una rutina que no vuelve.

## Funcionamiento

`DLLTERM.EXE` crea la memoria compartida con nombre `\SHAREMEM\DLLTERM.MEM`
(`dtcomun.h`). Después ejecuta cada caso en un proceso hijo con
`DosExecPgm(EXEC_ASYNCRESULT)`. Espera al hijo con
`DosWaitChild(DCWW_NOWAIT)` cada 50 ms. Si el hijo no termina en 30 s, lo
mata con `DosKillProcess` y lo espera. Al final escribe el resultado del
hijo y cada registro que dejaron el hijo y sus DLL, en el orden en que se
escribieron.

- El hijo es `DTEXE.EXE <caso>`, que importa `DTA` y `DTB`; `DTA` importa
  `DTC`. En el caso 14 el hijo es `DTFEXE.EXE`, que importa `DTF` y `DTA`.
  `DTF` importa además `DTA`, para que `DTA` se inicialice antes de que
  falle `DTF` sin depender de un orden de carga que ArcaOS no garantiza
  (D-174).
- Las cuatro DLL comparten la rutina de entrada de `dtent.asm`. Esa rutina
  guarda FS, los registros generales y EFLAGS tal como los dejó el cargador
  y llama a `DtEntrada` (`dtdll.c`).
- En la inicialización, la DLL abre la memoria con `DosGetNamedSharedMem`,
  registra su contexto y escribe una línea por `DosWrite`.
- En la terminación, la DLL registra su contexto **solo con escrituras en
  la memoria**, sin llamar a ninguna API. Después hace lo que pide el caso
  y, al final, escribe `S0 DLLTERM.dll<L> term=<n> reab=<r>` por `DosWrite` y guarda su
  APIRET en el registro (`wrc`, `wcb`). Así, si falta el registro, la
  rutina no se ejecutó; si falta solo la línea, `DosWrite` no funcionó
  (D-228).
- Cada registro empieza lleno de `0xEEEEEEEE`, y el lanzador escribe solo
  los campos que alguien escribió.

## Salida

Por caso: `<caso> exec`, `espera` (APIRET de `DosWaitChild`), `terminate`,
`result`, `ms` (duración), `matado` (1 si se agotaron los 30 s), `kill`
(APIRET de `DosKillProcess`, solo si se mató), `registros` y `perdidos`.
Por registro (`<caso>_r<k>`):

| Campo | Contenido |
| --- | --- |
| `tipo` | 1 inicialización, 2 terminación, 3 evento del EXE, 4 rutina de `DosExitList`, 5 llamada al manejador de excepciones, 6 la rutina de `DTA` despierta tras 10 s (caso 16) |
| `modulo` | `A`, `B`, `C`, `F` o `E` (el EXE) |
| `tid`, `pila_base`, `pila_tope` | `tib2_ultid`, `tib_pstack` y `tib_pstacklimit` del hilo que escribe |
| `esp`, `a4`, `a8`, `efl`, `fs`, `eax` … `ebp` | En una rutina de DLL: ESP al entrar (la dirección de la de retorno), `[ESP+4]`, `[ESP+8]`, EFLAGS, FS y los registros generales al entrar |
| `wrc`, `wcb` | APIRET y bytes de la línea por `DosWrite` de la rutina |
| `n_init`, `n_term` | Solo en las DLL: llamadas a la inicialización y a la terminación que vio esta instancia, contadas en sus propios datos (variante de D-250, 7) |
| `n_mem` | Solo en las terminaciones: llamadas a la terminación de esa letra, contadas en la memoria compartida |
| `dir_mem` | Puntero de la instancia a la memoria compartida al entrar (0 = falta) |
| `reabierta`, `rc_reabrir` | 1 si faltaba el puntero y la rutina reabrió la memoria con `DosGetNamedSharedMem`, y el APIRET de esa llamada. Una rutina que reabre no conserva el puntero ni hace acciones del caso |
| `hmod_init`, `dir_inst` | El `[ESP+4]` que guardó la instancia en su inicialización y la dirección de sus contadores |
| `pid`, `ppid`, `hmte` | Del PIB: los que guardó la instancia en su inicialización o, si reabrió, los que lee en ese momento con `DosGetInfoBlocks` |
| `x0` … `x11` | Datos del caso (abajo) |

Eventos del EXE (`tipo` = 3, `x0`): 1 inicio (`x1` caso, `x2` y `x3` valores
de las funciones importadas, `esp` = dirección del marco de `inicio.asm`); 2
va a terminar (`x1`, si existe, el contador del caso 7 o si el hilo del
caso 8 es dueño); 3 empieza un hilo secundario (`x1` su argumento); 4
`DosWaitThread` volvió (`x1` APIRET, `x2` TID, `x3` registros en ese
momento); 5 `DosCreateThread` (`x1` APIRET, `x2` TID); 6
`DosCreateMutexSem` (`x1` APIRET, `x2` HMTX); 7 `DosExitList(EXLST_ADD)`
(`x1` APIRET); 8 `DosSetExceptionHandler` (`x1` APIRET); 9 el hilo
secundario del caso 8 es dueño (`x1` APIRET); 10 volvió la petición del
hilo que espera en el caso 7 (`x1` APIRET); 11 la división del caso 17 no
lanzó la excepción (`x1` cociente).

## Casos

El código de salida del EXE es 40 + el número del caso. Con argumentos
(por ejemplo, `DLLTERM.EXE 14 17`), el lanzador corre solo esos casos; la
variante `DLLTERM-CADENA` de `S0.CMD` corre los casos 14 y 17 (D-250, 7).
Cada caso escribe además el PID del hijo (`pid`), y la salida empieza con el
del lanzador. Cada línea de `DosWrite` de una DLL lleva el contador de su
instancia (`term=<n>`) y, en la terminación, si reabrió la memoria
(`reab=<0|1>`).

| N.º | Caso | Qué hace el hijo | Datos del caso |
| --- | --- | --- | --- |
| 1 | `orden` | Vuelve de su entrada | Orden de los registros 1 y 2 |
| 2 | `contexto` | Igual que el caso 1 | Contexto completo de cada rutina: hilo, ESP frente al de la inicialización y a la pila, `[ESP+4]`, `[ESP+8]`, EFLAGS, FS y registros |
| 3 | `exit_uno` | `DosExit(EXIT_PROCESS)` desde el hilo 1, sin otros hilos | — |
| 4 | `exit_otro` | Un hilo secundario llama a `DosExit(EXIT_PROCESS)`; el hilo 1 duerme | Qué hilo ejecuta las rutinas |
| 5 | `hilo1_thread` | Un hilo secundario duerme; el hilo 1 llama a `DosExit(EXIT_THREAD)` (D-210) | Qué hilo ejecuta las rutinas |
| 6 | `no_ultimo` | Un hilo secundario sale con `EXIT_THREAD`; el hilo 1 lo espera y registra el evento 4 | Ningún registro de terminación antes del evento 4 |
| 7 | `vivos` | El hilo 1 crea un mutex propio y tres hilos: uno incrementa un contador sin parar, otro duerme y otro espera el mutex; 200 ms después, `EXIT_PROCESS` | `DTA`: `x0` y `x1`, el contador antes y después de un bucle de 200 millones de vueltas |
| 8 | `mutex_otro` | Un hilo secundario es dueño de un mutex; el hilo 1 llama a `EXIT_PROCESS` | `DTA`: `x0` petición con `SEM_IMMEDIATE_RETURN`, `x1` con 100 ms, `x2` a `x5` `DosQueryMutexSem` (APIRET, PID, TID, conteo), `x6` y `x7` dos `DosReleaseMutexSem`, `x8` a `x11` otro `Query` |
| 9 | `mutex_propio` | El hilo 1 es dueño de un mutex y llama a `EXIT_PROCESS` | `DTA`: como en el caso 8, sin `x1` |
| 10 | `recursos` | `EXIT_PROCESS` | `DTA`: APIRET de `DosOpen` (`x0`), `DosWrite` (`x1`) y `DosClose` (`x2`) de un archivo temporal; `DosAllocMem` (`x3`) y `DosFreeMem` (`x4`); `DosCreateMutexSem` (`x5`) y `DosCloseMutexSem` (`x6`); `DosQuerySysInfo` (`x7`); `DosSleep(0)` (`x8`); `DosCreateThread` (`x9`); `DosSleep(100)` (`x10`); `x11` = 1 si el hilo creado llegó a ejecutarse |
| 11 | `retorno` | Vuelve de su entrada | La rutina de `DTB` devuelve 0 y las demás 1: efecto sobre las otras rutinas y sobre `result` |
| 12 | `xcpt_rutina` | `EXIT_PROCESS` con un manejador registrado que anota cada llamada y no atiende la excepción | La rutina de `DTB` escribe en la dirección 0: si se ejecutan las demás, qué recibe el manejador y qué `terminate` y `result` recibe el padre |
| 13 | `xcpt_exe` | El hilo 1 escribe en la dirección 0, con el mismo manejador | Si se ejecutan las rutinas |
| 14 | `cadena` | `DTFEXE.EXE`: `DTF` devuelve 0 en su inicialización | Si `DTA` y `DTC` reciben su terminación; `terminate` y `result` |
| 15 | `exitlist` | Registra una rutina con `DosExitList(EXLST_ADD)`, orden 0, y vuelve de su entrada | Informativo (no se implementa en S13): orden relativo de la rutina (`tipo` = 4, `x0` = `[ESP+4]`) y de las terminaciones, y el hilo de cada una |
| 16 | `no_vuelve` | Vuelve de su entrada | `DTA`: `x0` instante de `QSV_MS_COUNT` antes de `DosSleep(10000)`; el registro de `tipo` = 6 lleva el APIRET (`x0`) y el instante después (`x1`). Si ArcaOS espera, interrumpe o mata el proceso |
| 17 | `division` | El hilo 1 divide por cero, con el manejador de los casos 12 y 13 | Si `result` toma la parte baja de `XCPT_INTEGER_DIVIDE_BY_ZERO` (`0xC000009B`), como el 5 del caso 13 tras `0xC0000005`. El evento 11 solo aparece si la división no lanzó la excepción |

- **Dual:** no (D-160). Varios casos terminan el proceso con una
  excepción o no vuelven.
- **Importaciones:** las de `lib/doscalls.lnk` que cada módulo usa. Son
  nuevas `DosKillProcess` (235), `DosWaitChild` (280), `DosExitList` (296)
  y `DosGetNamedSharedMem` (301), en la fila «Terminación de DLL» de
  `docs/fuentes.md`, y `DosGetInfoBlocks` (312), en su propia fila. Las
  demás ya tenían su fila.
- **Riesgo en ArcaOS:** las excepciones no atendidas de los casos 12 y 13
  pueden mostrar el volcado de registros de OS/2 en la pantalla. No sé
  si ese volcado detiene al hijo; si lo detiene, el límite de 30 s lo mata
  y la salida lo indica con `matado=1`.
- **Excluido de la comparación:** no aplica.
