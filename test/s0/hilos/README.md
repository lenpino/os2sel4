# HILOS (grupo G)

Observa los hilos (Spec S10, R0, enmienda de S0; D-208 a D-210). Solo el
hilo 1 escribe; los demás guardan lo que ven y esperan con `DosSleep(1)`.

| Caso | Qué observa |
| --- | --- |
| `ulpri` | `tib2_ulpri` del hilo 1 |
| `secuencia` | TID de tres hilos; uno termina y se espera; TID del siguiente; todos terminan; TID de uno más |
| `entrada` | Primera instrucción del hilo (`hilent.asm`): EAX a EDI, EBP, ESP (distancia a `tib_pstacklimit`), EFLAGS, registros de segmento, `[ESP+0]`, `[ESP+4]` (el parámetro, `0x12345678`), palabras de control y de estado de la FPU; `tib2_ultid`, `tib2_ulpri` y tamaño de la pila del hilo nuevo |
| `pila_sparse`, `pila_commit` | `DosQueryMem` sobre la pila de 64 KB de un hilo creado con `STACK_SPARSE` o `STACK_COMMITTED`, tramo por tramo, desde el propio hilo |
| `pmin_s0`, `pmin_s4`, `pmin_s8`, `pmin_c0`, `pmin_c4`, `pmin_c8` | Pila mínima (S10, R7): `cbStack` = 0, 4096 y 8192, con `STACK_SPARSE` (`s`) y con `STACK_COMMITTED` (`c`). `DosQueryMem` recorre el objeto de la pila desde su base (`tib_pstack`) hasta su fin, que es la primera región libre o la primera página de otro objeto. Informa el tamaño según el TIB, los tramos y, por separado, el tamaño del objeto, los bytes comprometidos (con `PAG_COMMIT` y sin `PAG_GUARD`) y los de guarda (`PAG_GUARD`). Agregados el 29 de octubre de 2026 para la próxima corrida; todavía no tienen referencia de ArcaOS |
| `resume` | `DosResumeThread` sobre un hilo creado con `CREATE_SUSPENDED` (si corrió antes, APIRET, si corrió después), sobre el mismo hilo ya terminado, sobre uno en ejecución, sobre el hilo 1 desde sí mismo y sobre el TID 999 |
| `propio` | `DosWaitThread` con `DCWW_NOWAIT` sobre el hilo 1 desde el hilo 1 y desde otro hilo, y sobre sí mismo desde ese hilo |
| `cero_uno` | `DosWaitThread` con `ptid` = 0 mientras termina un hilo |
| `cero_esc` | Lo mismo tres veces, con tres hilos que terminan con 100 ms de diferencia (cuál devuelve cada espera) |
| `cero_sim` | Tres hilos que terminan a la vez: una espera con `ptid` = 0 y, 300 ms después, otra con `DCWW_NOWAIT` |
| `mismo_tid` | Dos hilos esperan el mismo TID mientras termina |
| `cero_esperan` | Dos hilos esperan con `ptid` = 0 mientras termina un tercero, y otra vez después de pedirles que terminen |
| `cero_solo` | Al final, solo si no queda ningún hilo: `ptid` = 0 sin otros hilos, con `DCWW_NOWAIT` y luego con `DCWW_WAIT` |

Variantes, cada una en su propio proceso (D-160), compiladas del mismo
archivo:

| Variante | Programa | Qué observa |
| --- | --- | --- |
| `UNO` | `HILOSU.EXE` | El hilo 1 sale con `DosExit(EXIT_THREAD, 33)` con otro hilo vivo; ese hilo escribe 300 ms después y sale con `DosExit(EXIT_THREAD, 55)`: el `ERRORLEVEL` de `S0.CMD` dice si el proceso siguió y con qué código |
| `RETORNO` | `HILOSR.EXE` | Lo mismo, pero el último hilo retorna 77 de `pfn` |
| `NPTID` | `HILOSN.EXE` | `DosCreateThread` con `ptid` nulo, con el manejador de `lib/xcpt.c` |
| `NPFN` | `HILOSF.EXE` | `DosCreateThread` con `pfn` nulo |
| `PADRE` | `HILOSP.EXE` | Ejecuta `HILOSU`, `HILOSR` y `HILOSF` con `EXEC_SYNC` y escribe sus `RESULTCODES` |

- **Dual:** sí, salvo `HILOSP.EXE` (importa `DosExecPgm`, fuera del mapa).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosSleep` (229), `DosCreateThread` (311), `DosWaitThread` (349),
  `DosResumeThread` (237) y `DosQueryMem` (306); `HILOSN.EXE`, además,
  `DosSetExceptionHandler` (354) y `DosUnsetExceptionHandler` (355);
  `HILOSP.EXE`, `DosExecPgm` (283). Filas en `docs/fuentes.md`.
- **Riesgo:** si en ArcaOS una espera con `ptid` = 0 sin otros hilos no
  vuelve, `cero_solo` queda bloqueado al final (la salida anterior ya está
  escrita); se interrumpe con Ctrl+C y la falta de la línea `fin` lo indica.
- **Reglas de comparación (revisadas con la corrida de ArcaOS del 29 de
  octubre de 2026):**
  - se excluye `[ESP+0]` al entrar en `pfn`, una dirección de DOSCALLS;
  - pilas (D-208, desviación temporal): os2sel4 compromete la pila entera
    sin página de guarda, y la regla `desvio` acepta solo esa distribución,
    un tramo de 64 KB con `0x00010013`;
  - `cero_sim` (D-209): el hilo que devuelve la espera con `ptid` = 0 no se
    compara exactamente; tiene que ser uno de los tres elegibles.
- **Referencias:** `test/fixtures/s0/HILOS.txt` y las de las variantes
  `NPFN`, `NPTID`, `UNO` y `RETORNO`. `PADRE` no tiene referencia: no es
  dual y su salida tiene varias corridas.
