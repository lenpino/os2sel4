Servidor OS/2 de producción (Spec S6b; D-14, D-26 a D-29, D-147 a D-157): fachada OS/2 sobre los servicios núcleo de S8.

- `os2.c`: ELF `os2`, el servidor con `personality` y `bootfs` de `servers.toml`.
  - Un solo bucle (`srv_loop`) atiende a todos los procesos (Spec S9, D-201). Tras `task.ready` lanza la lista `startup` de la tabla de arranque (D-147) con `os2_exec`, que crea el proceso con `lib/os2exec` (con `proc.create`, sin padre; registro global de módulos, instancias, bloque de arranque, TIB y bloque de D-38). En serie, por omisión, el siguiente se lanza desde el bucle cuando termina el anterior; con `startup_mode = "parallel"` se lanzan todos al arrancar, hasta `os2_max_procs` (el resto registra `os2: carga <NOMBRE> falla QUOTA_EXCEEDED procesos <n>`). Una carga fallida se registra y la lista sigue. Cuando la lista terminó y no queda ningún proceso, registra `os2: arranque terminado`.
  - Servicios: `os2proc` (`exit`, `thread_start`, `exception`, `flush_all`, `start_fail` y `start_done`), `os2mem` (`DosAllocMem` y `DosFreeMem` sobre `lib/os2mem` con el límite global de D-157) y `os2sys` (`DosQueryCp` = `[437, 437, 850]`, solo entradas ULONG completas con un búfer corto, D-167; y `DosQuerySysInfo` con la tabla de la spec: valores observados en ArcaOS, propios de os2sel4 o, si están marcados «S0», provisionales; D-170). Desde la enmienda E1 de ST (D-215), `QSV_MS_COUNT` (14) son los ms del último tic de la cuadrícula de `lib/os2tick`, módulo 2^32 (avanza de a 31 ms), y `QSV_TIMER_INTERVAL` (22) sale de `os2_timer_interval` de `servers.toml` (310).
  - Terminación (D-155; Spec S9, D-197 y D-198): `DosExit`, `os2proc.exception`, `start_fail` y la falla del monitor que notifica la root task programan el fin del proceso, que corre después de responder (`srv_after_reply` de `lib/srvloop`): `proc.terminate` con el motivo neutro (`DosExit` → `EXIT` y su código; excepción → `FAULT` y el tipo; `start_fail` → `EXIT` y 295) y, cuando `proc` responde, libera su estado y registra `os2: fin`. Una carga fallida después de `proc.create` termina con `START_FAILED` (`lib/os2exec`). El bloque de arranque es memoria no confiable: `start_fail` y `start_done` se validan con la copia del servidor; otro uso termina el proceso con `tipo=6`.
- Recorre el *bootfs* con el lector CPIO de la root task (`roottask/cpio.c`, C autónomo); los módulos se buscan en la raíz sin distinguir mayúsculas (D-149).

Registros en COM2 (formato fijo; los leen las pruebas):

```
os2: exec <NOMBRE> pid=<n> hmod=<n>
os2: fin pid=<n> motivo=exit codigo=<c>
os2: fin pid=<n> motivo=excepcion tipo=<k> eip=<x> modulo=<M> offset=<x>
os2: fin pid=<n> motivo=init codigo=295 modulo=<M>
os2: carga <NOMBRE> falla <estado> <detalle>
os2: arranque terminado
```

`tipo` es el `kind` de `os2proc.exception` (D-89, D-92); 5 también para una falla del monitor en el host y 6 para el protocolo de arranque violado. Sin módulo conocido, `modulo=-`. Con `OS2_ESTADISTICAS` (solo la imagen de prueba S6b) registra además, tras cada proceso, `os2: estadisticas …` con los contadores de `vmctl`, `objects`, la consola y `task` y el piso de la arena compartida. Compilado con `GEN_CHECK_STATUS`: un estado no declarado se registra con «os2: estado no declarado». Desde ST, `QSV_MS_COUNT` (índice 14) son los milisegundos de `clock_now()` módulo 2^32 (D-191). Con `OS2_MEDIDAS` (solo la imagen `s9p`; latencia de la carga en el bucle, D-201) registra `os2: medida exec <NOMBRE> us=<n>` por cada `os2_exec` y `os2: medida query_sysinfo pid=<n> recepcion_ns=<t> espera_max_us=<n> atencion_us=<n>` por cada `query_sysinfo` (espera máxima = recepción − fin del `os2_exec` del proceso; atención = fin del manejador − recepción); `scripts/latencia.py` los resume.
