# Imagen SM: semáforos mutex con hilos reales (Spec SM, R4; solo B)

Prueba de integración de los semáforos mutex de la personalidad OS/2, de sus
plazos y de la alarma de `time.alarm` (D-216 a D-219, D-247). `servers.toml`
es el de la imagen `s10` con `startup = ["SEMTEST.EXE"]`; los límites que no figuran toman el valor por omisión de `stubgen`; el cambio de la imagen
se copia a mano si cambia el de `s10`, como en las demás imágenes.

- Construcción: `scripts/build.sh B sm`.
- Prueba: `scripts/test-sm.sh B` (VMware Fusion; está en `ci.sh --run`), con
  `scripts/sm_comprobar.py` sobre COM1 y COM2.
- Solo existe en B: el monitor necesita VT-x.

## `SEMTEST.EXE` (`semtest.c`, sobre la biblioteca de S0)

Solo el hilo 1 escribe. Los demás hilos dejan lo que ven en variables y el
hilo 1 las lee cuando terminan. Cada espera del hilo 1 tiene límite, de modo
que un caso colgado se informa («colgado») y el siguiente corre.

- `contador`: cuatro hilos suman 10 000 veces cada uno a un contador
  compartido dentro del mutex. Un `DosSleep(0)` cada 64 vueltas obliga a los
  demás a esperar en el servidor. El total debe ser 40 000.
- `plazos`: `DosRequestMutexSem` sobre un mutex que posee el hilo 1, con 0, 1,
  31 y 100 ms. Todos dan 640. Con 31 y 100 ms se comprueba una cota inferior
  de la diferencia de `QSV_MS_COUNT`, cuyo paso es de 31 ms.
- `carrera` (caso 10 de la spec): 200 veces, el hilo 1 libera entre 0 y 80 ms
  después de que otro hilo empieza a esperar con un plazo de 40 ms. Cada
  espera termina exactamente una vez, con 0 (y `DosQueryMutexSem` muestra al
  que esperaba como dueño) o con 640 (y no es dueño). Nunca con ambos.

- `anidar`: el dueño pide el mutex 65 535 veces (la siguiente da 103); `Query`
  da el conteo; las 65 535 liberaciones dan 0 y una más da 288.
- `no_dueno`: 288 al liberar desde un hilo que no es el dueño y sobre un mutex
  libre; 301 al cerrar uno con dueño.
- `maximo`: se crean mutex hasta llenar la tabla de `os2_max_sems` (64): el
  siguiente da 290; tras cerrarlos, la tabla vuelve a servir.
- `muerto` (R5, D-246): un hilo dueño termina con dos hilos esperando. Las dos
  esperas reciben 105 una sola vez, `Query` da 105 con el TID del dueño muerto
  y conteo 1, pedir (inmediato e indefinido) y liberar dan 105 y cerrar da 0.
- `tid` (caso 11): una espera vence (640) y su hilo termina; se crea otro hilo
  (se registra si repite el TID); el hilo 1 libera y el mutex queda libre. Un
  dueño termina, otro hilo nuevo llama a `DosReleaseMutexSem` y recibe 105
  (D-246; la spec decía 288 antes de D-246 y esa línea queda reemplazada).
- `fin`: el último caso. El hilo 1 vuelve con dos hilos bloqueados en el
  servidor, uno sin plazo y otro con 10 minutos. Al terminar el proceso, COM2
  debe mostrar `esperas=0`, `alarma=0` y `banco=0`.

## Qué comprueba el script

- COM2: los seis servidores listos; un solo `os2: exec SEMTEST.EXE`; su
  `os2: fin` con `motivo=exit codigo=0`; después, `os2: sem esperas=0
  alarma=0 banco=0`; `os2: arranque terminado`; y una última línea de estadísticas
  sin frames ni espacios en uso. Ninguna línea de falla.
- La línea `os2: sem esperas=<n> alarma=<instante> banco=<b>` solo existe con
  `OS2_SEM_ESTADISTICAS` (esta imagen). Dice cuántas esperas quedan en las
  colas, qué instante tiene armado `time` y cuántas respuestas diferidas siguen
  en uso; con el sistema en reposo los tres deben ser 0 (D-218, R5).
- COM1: el contador exacto, los cuatro plazos con 640, y en `carrera` 200
  iteraciones sin violaciones (`mal` = 0), sin esperas colgadas, con `con_0` +
  `con_640` = 200 y con los dos desenlaces vistos.
