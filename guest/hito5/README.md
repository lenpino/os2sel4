# `guest/hito5`

Programa de aceptación del hito 5: `HITO5.EXE` y `HITO5.DLL` (Spec H5, parte
H5a; D-139, D-226 a D-228). C de Open Watcom sin biblioteca C (`-zl`), LX de
32 bits, con importaciones explícitas en `hito5.lnk` y en `scripts/guest.sh`.
Lo compila `scripts/guest.sh` en `out/guest/`.

Con `-dH5_BM` y `-bm`, `hito5.c` da la variante informativa `HITO5BM.EXE`, con
la biblioteca C y `_beginthread` (D-227). Solo se vuelca: no entra al mapa del
hito 5 ni se ejecuta en os2sel4.

| Archivo | Contenido |
| --- | --- |
| `hito5.h` | Tipos, constantes y firmas de las APIs usadas. |
| `h5ini.asm` | Entrada del EXE (D-37) y su pila. |
| `hito5.c` | El programa. |
| `hito5dll.c` | La DLL: inicialización y terminación por proceso y función de registro. |
| `hito5.lnk` | Importaciones del EXE. |
| `HITO5.CMD` | Corrida de referencia en ArcaOS; lo copia `scripts/h5-paquete.sh`. |

La salida correcta por el handle 1 es la línea de diagnóstico
`hito5: esperas cero=<a> invalido=<b>`, luego la línea
`hito5: hilos=4 registros=4000 bytes=210361 dll=ok` y, después, la línea
`hito5.dll: terminacion` de la DLL. El orden de los hilos no aparece en
ninguna salida.

La línea de diagnóstico es de D-259. Un hilo puede terminar antes de que el
hilo 1 lo espere, y entonces `DosWaitThread` devuelve 309 (D-209). Cada hilo
pone su marca de trabajo completado con el mutex tomado, después de su
último registro y de la llamada a la DLL. El hilo 1 acepta 0, o acepta 309
si la marca de ese hilo, leída con el mutex tomado, está puesta. `a` cuenta
las esperas que dieron 0 y `b` las que dieron 309 con la marca puesta. La
suma es 4, y los valores dependen de la planificación.

## Códigos de salida

`HITO5.EXE` termina con `DosExit(EXIT_PROCESS, código)`: 0 si todo es correcto
o el código fijo de la primera comprobación que falló.

| Código | Comprobación fallida |
| --- | --- |
| 1 | `DosAllocMem` del búfer de lectura |
| 2 | `DosAllocMem` del búfer de escritura |
| 3 | `DosCreateMutexSem` |
| 4 | `DosOpen` de `HITO5.DAT` |
| 5 | `DosCreateThread` |
| 6 | `DosWaitThread`: un valor distinto de 0 y de 309, 309 sin la marca del hilo, o un error al tomar o liberar el mutex para leer la marca (D-259) |
| 7 | `DosRequestMutexSem` en un hilo |
| 8 | `DosWrite` de un registro |
| 9 | Cantidad escrita de un registro distinta de 32 |
| 10 | `DosReleaseMutexSem` en un hilo |
| 11 | `DosWrite` de 441 bytes |
| 12 | Cantidad escrita distinta de 441 |
| 13 | `DosWrite` de 81 920 bytes |
| 14 | Cantidad escrita distinta de 81 920 |
| 15 | `DosSetFilePtr` |
| 16 | Posición distinta de 0 tras `DosSetFilePtr` |
| 17 | Primer `DosRead` |
| 18 | Cantidad leída distinta de 131 072 |
| 19 | Segundo `DosRead` |
| 20 | Cantidad leída distinta de 79 289 |
| 21 | Tercer `DosRead` |
| 22 | Cantidad leída distinta de 0 en el tercer `DosRead` |
| 23 | Número de hilo fuera de rango en un registro |
| 24 | Índice fuera de orden dentro de un hilo |
| 25 | Patrón incorrecto en un registro |
| 26 | Un hilo sin sus 1000 registros |
| 27 | Contador de la DLL distinto del calculado |
| 28 | Suma de la DLL distinta de la calculada |
| 29 | Contenido de la escritura de 441 bytes |
| 30 | Contenido de la escritura de 81 920 bytes |
| 31 | `DosClose` |
| 32 | `DosQueryMutexSem` |
| 33 | Mutex con dueño (conteo distinto de 0) |
| 34 | `DosCloseMutexSem` |
| 35 | `DosFreeMem` del búfer de lectura |
| 36 | `DosFreeMem` del búfer de escritura |
| 37 | `DosWrite` de la línea de diagnóstico o del resumen, o cantidad escrita distinta |
