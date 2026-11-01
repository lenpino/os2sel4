# Imagen S10W: banco de `DosWaitThread` (S10, R8; D-209; solo B)

Prueba del banco de respuestas diferidas del servidor OS/2 con el servidor
de producción en modo paralelo, como `s9p`. `servers.toml` es el de
producción con 16 `ESPERAS.EXE` en la lista `startup` y `startup_mode =
"parallel"`.

- Construcción: `scripts/build.sh B s10w`.
- Prueba: `scripts/test-s10w.sh B` (VMware Fusion; está en `ci.sh --run`),
  con `scripts/s10w_comprobar.py` sobre COM1 y COM2.

## `ESPERAS.EXE` (`esperas.c`, sobre la biblioteca de S0)

El hilo 1 crea 14 hilos. Cuando todos existen, cada uno se bloquea en
`DosWaitThread` con `DCWW_WAIT`: los pares esperan el TID del hilo
siguiente y los impares esperan a cualquier hilo (`ptid` = 0). Ningún hilo
termina antes de R9, así que ninguna espera vuelve. El hilo 1 espera a que
todos estén por esperar, duerme 3000 ms para que los 16 procesos lleguen al
mismo punto, escribe sus líneas y termina el proceso con
`DosExit(EXIT_PROCESS, 0)`.

## Qué comprueba el script

- Los 16 procesos terminan con `motivo=exit codigo=0`.
- Después de cada «os2: fin» aparece «os2: esperas liberadas pid=<n>
  fichas=14 banco=<b>»: el servidor liberó las 14 fichas del proceso con
  `gen_defer_drop`, sin responder, cuando `proc.terminate` respondió (D-198,
  D-209).
- En el primer fin hay 224 fichas en uso (16 × 14), y el banco baja 14 en
  cada fin hasta 0.
- La última línea de estadísticas está en reposo: 0 frames usados y 0
  espacios.
- En COM1, cada proceso informa 14 hilos creados, 14 por esperar y ninguna
  espera vuelta.
- Ninguna línea de falla, ni «os2: hilo falla» ni «os2: banco de esperas
  lleno».

## El banco lleno no es alcanzable en B

El banco tiene `os2_max_procs` × (`max_threads` − 1) = 240 fichas, una por
hilo de cada proceso, incluido el hilo 1. Si los 15 hilos de un proceso
están bloqueados, ninguno puede terminarlo, y S10 no tiene terminación
externa. Por eso esta imagen llega a 224 fichas. Las 240, el banco lleno, el
aviso de COM2 y el 8 se prueban en el host (`banco_de_esperas` de
`test/os2exec/test_arranque.c`). Es la invariante de D-209: el banco se
dimensiona para no llenarse nunca.
