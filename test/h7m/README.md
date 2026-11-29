Imagen de medición de la latencia de la carga de un hijo en el bucle de
`os2` (Spec H7, R2; D-201, D-286 y D-289, 5). Solo existe en B, porque el
monitor necesita VT-x. Como `h6bm`, se compila en `build-B` de
`scripts/ci.sh` y no forma parte de `run-B`: mide rendimiento y depende del
entorno.

- **Contenido:** los servidores de `h7` (`test/h7/servers.toml`) con
  `OS2_MEDIDAS` y `OS2_MEDIDAS_DIFERIDAS` en `os2` y en el monitor, y
  `startup = ["CARGALAT.EXE"]` con `PATH=D:\`. `CARGALAT.EXE` lo compila
  `scripts/s0-build.sh` desde `test/h7m/cargalat.c`. No es una sonda de
  S0: `S0.CMD` no lo ejecuta.
- **CARGALAT.** El padre lanza `Q` con `EXEC_ASYNCRESULT`. `Q` es el otro
  proceso: llama a `DosQuerySysInfo` y hace una pausa con un bucle vacío,
  hasta que existe el archivo de marca `CARGALAT.FIN` o hasta 4000
  consultas. El padre espera 200 ms y hace 30 veces `EXEC_SYNC` de `X`, un
  hijo que termina enseguida, con `DosSleep(1)` entre carga y carga para
  que `Q` corra entre dos cargas. Después crea la marca y espera a `Q`.
- **Medidas diferidas.** Escribir una línea en COM2 le cuesta a `os2` unos
  2 ms, más que una carga. Por eso, en esta imagen, `os2` y el monitor
  guardan las medidas en memoria. `os2` las escribe al terminar el
  arranque, y el monitor justo antes de enviar `DosExit`. Cada
  `DosExecPgm` y cada `DosQuerySysInfo` llevan el número de secuencia de su
  proceso (`seq`), así que una línea perdida en COM2 pierde una muestra y
  no corre el emparejamiento.
- **Prueba:** `scripts/test-h7m.sh B [corridas]` arranca la imagen las veces
  pedidas. Cada arranque debe terminar sin fallas de carga ni excepciones.
  `scripts/latencia_h7.py` resume las medidas, sin umbral, y la carpeta
  `out/corridas/h7m/<fecha y hora>/` guarda el COM2 de cada arranque, el
  resumen, el commit y el SHA-256 de los binarios.
