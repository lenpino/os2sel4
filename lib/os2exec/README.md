Carga y ciclo de vida de los procesos OS/2 (Spec S6b; D-148 a D-157), común al servidor OS/2 y a `s4test` (D-154). C autónomo, sin seL4, probado en el host (`test/os2exec/`).

- `os2exec.h`: interfaz. Los servicios del núcleo (`vmctl` y el *bootfs*) llegan en `struct os2exec_ops`, que en el host es falsa (como D-52).
- `arranque.h`: bloque de arranque privado entre `os2exec` y el trampolín de DOSCALLS (D-150; sus desplazamientos se repiten en `guest/doscalls/arranque.inc` y una prueba los compara), bloque TIB por hilo (TIB y TIB2 en `0x30` bytes con la cola en cero, D-40, D-41, D-151, D-165), GDT por hilo (D-131), bloque por hilo de la paginación del invitado y página de memoria local (S10; D-205, D-206) y unidad de la ruta (D-152).
- `proceso.c` (R4): secuencia de creación (S8, «Secuencias de la personalidad»), bloque TIB, bloque de D-38 (ruta completa y `argv0` = nombre invocado, D-169), bloque de arranque, `thread_start`, `start_fail`, `start_done` y terminación (D-133).
- `servicios.c` y `servicios.h` (R7): `os2exec_ops_sel4`, los servicios de `struct os2exec_ops` sobre seL4 (clientes generados de `task`, `vmctl` y `objects`, ventana de carga de D-82, and since H10a `files.hold` and `files.read` on the first implementer of `files`, with no CPIO reader, D-343). Los usan el servidor OS/2 y `s4test`; no entran en las pruebas del host.
- `registro.c` (R3): registro global de módulos (D-148, D-157), instancias por proceso, búsqueda en la raíz del *bootfs* sin distinguir mayúsculas (D-149; since H10a, along LIBPATH, with the identity of a module being its file within its volume, and its bytes in the reserve: those of an EXE until its last instance, those of a DLL as long as its entry, D-343), resolución de importaciones por ordinal, por nombre y constantes absolutas (D-42, con `gen_constants`), rechazos de D-148 y D-150, reservas, páginas y fixups sobre `lib/lx`. Desde S10 (R6b; D-237), cada módulo conserva al registrarse la tabla de sus objetos LX (base, vsize, indicadores 0001h, 0002h y 0004h y fin del objeto), los objetos del EXE quedan descritos en la arena con su vsize y sus indicadores LX, y `os2exec_consultar_mem` resuelve `os2mem.query` (`DosQueryMem`) con la arena del proceso y los objetos de sus DLL, que llevan `PAG_SHARED` por clase; fuera de todo objeto da 487, y con `pcb` = 0, 87.

## Registro e instancias

- Una entrada por módulo distinto, por su ruta canónica (mayúsculas; un módulo importado `X` se busca como `X.DLL`).
- Una DLL recibe en su primera carga una región de la arena compartida (`lib/os2mem`, `arena_global_asignar`) que conserva la disposición relativa de sus objetos: un único `delta` la reubica. La dirección no se reutiliza en la sesión y la entrada sobrevive con `instancias` = 0; una recarga usa la misma base.
- El EXE se registra sin dirección global: se ubica en sus bases de enlace con reservas exactas de `lib/os2mem` en la arena privada del proceso, atada al piso global.
- Orden de carga: recorrido en profundidad desde el EXE por la tabla de módulos importados; un módulo ya instanciado no se recarga (se admiten ciclos). El orden de inicialización es el inverso (*Control Program API*, p. 10).
- Fixups de 16 bits (Spec H6b, R2; D-273): antes de reservar o escribir
  cualquier objeto de un módulo, `cargar_modulo` valida todos sus fixups con
  `lx_check_fixups`, y antes comprueba que cada objeto `16:16_ALIAS` empiece
  en un límite de 64 KB y no pase de 64 KB (`alias_alineados`; D-277, 4).
  Un objeto desalineado da «objeto 16:16 desalineado» con el módulo, el
  objeto en `valor` y la base encontrada en `direccion`; no se recoloca. El
  destino de un 13h lo comprueba `alias16`: un objeto `16:16_ALIAS`
  ejecutable, propio o de `VIOCALLS` o `KBDCALLS`; el valor es el selector
  del mapeo tiled y el offset. El 06h recibe `SEL_CODIGO` de
  `lib/selectores/selectores.h` (D-88). `wlink` y la arena ya colocan los
  objetos en límites de 64 KB; el cargador lo comprueba en lugar de
  recolocarlos.
- Invariante: los fixups solo dependen de direcciones globales, así que los bytes de una DLL reubicada son idénticos en todo proceso (prueba 2).

## Arranque (D-150)

1. `os2exec_crear`: `os2exec_proc_crear` (`proc.create(1, monitor)` → `vmctl.space_create` → proceso con su arena) → carga de los módulos (DOSCALLS se agrega si nadie la importó) → reservas del bloque TIB, del bloque de D-38 y del bloque de arranque (64 KB cada una, por primer hueco de la arena privada) → `os2exec_iniciar_hilo` (regiones `internal` del hilo 1 con `os2exec_reservar_hilo` → `objects.install` de 0, 1 y 2 hacia la consola → `task.create_thread` → `task.start_thread`). Si algo falla después de `proc.create`, se deshace con la terminación (`START_FAILED`). `s4test` usa solo `os2exec_proc_crear`, `os2exec_iniciar_hilo` y `os2exec_terminar`, con sus propios objetos (D-154).
2. `os2exec_thread_start` (una vez por hilo arrancado): para el hilo 1, EIP = `DOS_TRAMPOLINE` (ordinal `0xFFF2` de DOSCALLS) y ESP = `exe_esp − 4` con `[ESP]` = dirección del bloque; para un hilo de `DosCreateThread` (S10, R7), EIP = `DOS_THREAD_ENTRY` (ordinal `0xFFF3`) y ESP = tope de su pila − 8, con `[ESP]` = `pfn` y `[ESP+4]` = `param`. En los dos casos, el bloque TIB del hilo y, desde S10 (R3), `pgdir` = bloque por hilo y `tlm` = `0x1BC0_0000`. Desde S10 (R5b), el TID de OS/2 escrito en `tib2_ultid` debe ser el del registro de hilos (`struct os2exec_hilo`) para el índice de TCB del llamador, que es la ranura de épocas (D-213, B1); si no, devuelve `INTERNAL`. Un índice de TCB sin hilo arrancado en el registro da `INVALID_ARGUMENT`.
3. `os2exec_crear_hilo` (`DosCreateThread`, S10, R7; D-27, D-208): el menor TID libre ≥ 2 y el menor índice de TCB libre ≥ 2; primero las regiones `internal` de ese índice (reserva crítica) y después la pila (cuota y resto: `cbStack` redondeado a 4 KB, comprometida entera también con `STACK_SPARSE`; desde la precisión de D-208 del 1 de noviembre de 2026, `cbStack` = 0 da 87 antes de reservar nada). El bloque TIB va en `tib + (TID − 1) × 0x30`, dentro de la reserva del TIB del hilo 1 (D-40, D-165, observado en `TIBHILO`), con `tib_ordinal` nuevo y el `tib2_ulpri` del creador. Después escribe la pila inicial, `task.create_thread` con la prioridad seL4 del creador y, salvo con `CREATE_SUSPENDED`, `task.start_thread`. Ante un fallo libera lo reservado y el registro no cambia. Devuelve 0, 8, 164 u `OS2EXEC_HILO_INTERNO`. `os2exec_reanudar_hilo` (`DosResumeThread`): 0 sobre un hilo nunca arrancado, 90 sobre otro hilo vivo o el propio, 309 sin hilo.
4. Esperas (`DosWaitThread`, S10, R8; D-209): `os2exec_esperar_hilo` da 87 con una `option` distinta de `DCWW_WAIT` y `DCWW_NOWAIT`, antes de las demás comprobaciones (precisión de D-209 del 2 de noviembre de 2026); da 309 sobre sí mismo, sobre el hilo 1, sobre un TID sin hilo y con `ptid` = 0 sin otro hilo vivo aparte del que llama y del hilo 1; con `DCWW_NOWAIT`, 294. Si no, difiere la petición con la función que le pasa el servidor y guarda la ficha en la entrada del hilo que espera; con el banco lleno avisa por `ops->aviso` y da 8. `os2exec_hilo_termino` devuelve las esperas que responde el fin de un hilo: las de ese TID y las de `ptid` = 0 (se conecta al fin del hilo en R9). `os2exec_fichas_proceso` devuelve las fichas pendientes de un proceso, que el servidor libera sin responder cuando `proc.terminate` responde.
5. Fin de un hilo (`DosExit(EXIT_THREAD)`, S10, R9; D-208, D-210): `os2exec_hilo_salir` sigue los pasos de D-208. Primero `task.stop_thread`. Después responde las esperas del hilo (`os2exec_hilo_termino`), cancela su espera en `time` y sube la generación de la entrada. Por último libera la pila y las regiones internas, pone en cero el bloque TIB y deja la entrada libre. La entrada nueva conserva la generación, y el índice de TCB libre se reutiliza.

## Regiones `internal` de cada hilo (S10, R3; D-131, D-205)

`os2exec_reservar_hilo(x, p, tid, e)` reserva y compromete con `vmctl` (`INTERNAL`, `EXACT` y `COMMIT`):

| Región | Dirección | Tamaño | Derechos en la EPT |
| --- | --- | --- | --- |
| GDT (D-131) | `0xF000_0000 + tid × 0x2000` | 8 KB | R |
| Directorio y tabla | `0xF400_0000 + tid × 0x4000` | 8 KB | R y W (modificación provisional de D-205 en R2; D-205 pide solo lectura, pendiente de la configuración C) |
| Frame de memoria local | bloque + `0x2000` | 4 KB | R y W |

Desde S10 (R4), la lista está en `internas.h` (`OS2EXEC_INTERNAS`), un encabezado sin dependencias. `os2exec_reservar_hilo` recorre esa lista, y el servidor de memoria la usa para calcular el mínimo absoluto de su reserva crítica (D-211). Así, una región nueva sube el mínimo sin copiar constantes. Las constantes de la GDT y del bloque (`OS2EXEC_GDT`, `OS2EXEC_BLOQUE_*`, `OS2EXEC_TLM`) también están en `internas.h`, que `arranque.h` incluye.

Ninguna aparece en el mapa de páginas: un puntero de API hacia ellas da `ERROR_INVALID_ADDRESS`. La paginación del invitado no las presenta: la GDT es de supervisor y el resto de la región de sistema no está presente. La destrucción del espacio las libera. El hilo 1 las recibe en `os2exec_iniciar_hilo`; los demás hilos, en `os2exec_crear_hilo` (S10, R7), que las libera si la creación falla después.
3. `os2exec_start_fail(hmod)`: válido antes de `start_done` y con `hmod` en la copia del orden que guarda el servidor (nunca se lee del bloque). `os2exec_start_done`: marca las instancias como inicializadas y libera el bloque.
4. `os2exec_terminar(p, motivo, codigo)`: `proc.terminate` (que ejecuta `task.quiesce` → `proclife.exit` de `objects` y memoria → `task.destroy`, Spec S9) y, cuando responde `OK`, `os2exec_descargar`. Los procesos se crean con `proc.create`; un fallo después de crear el proceso lo termina con `START_FAILED`.
   - Liberación pendiente (precisión de D-198, BUG-001). Si `proc.terminate` responde otro estado (`BUSY`: el proceso queda en `CLEANUP_PENDING` en `proc`), el proceso queda con `p->liberando`. Se conservan la entrada del registro local (regiones y módulos), los contadores de instancias de las DLL y la ranura, que no se reutiliza. El servidor descarta igual las fichas de `DosWaitThread`, las esperas de mutex y el estado de las rutinas de terminación, sin responder (D-252, 5); las rutinas no se vuelven a ejecutar.
   - `os2exec_liberar_pendientes` es una pasada que el servidor hace en cada terminación y en cada carga posteriores: una sola `proc.query` por proceso pendiente. Con `OK` y `EXITED` (3), o con `NOT_FOUND`, libera el proceso y avisa «`os2: liberacion completada pid=<n>`». Con `CLEANUP_PENDING` o con un error de `proc.query`, lo conserva. Con `RUNNING` también lo conserva y avisa «`os2: liberacion pendiente con proc RUNNING pid=<n>`», porque es una anomalía. `NOT_FOUND` no confunde un índice reutilizado porque el `procid` lleva generación (D-132). `proc` asigna `EXITED` solo al final de la limpieza, después de `task.quiesce`, de cada `proclife.exit` y de `task.destroy`.
   - Límite: la liberación depende de que la personalidad tenga actividad posterior, sin progreso autónomo ni plazo acotado, como el reintento de `proc` (D-198). Mientras tanto, un proceso pendiente no cuenta como vivo para la lista de arranque y no atiende peticiones, fallos ni fines.
   - Un arranque fallido antes de que exista la ranura (`vmctl.space_create` fallido o sin ranura libre) no tiene entrada que conservar. Si `proc.terminate` no responde `OK`, avisa «`os2: arranque fallido, proc.terminate estado=<n>`» y solo `proc` reintenta.

El bloque de arranque es memoria no confiable del invitado: el servidor no deduce estado leyéndolo.

## Rechazos (estado `INVALID_ARGUMENT`)

Objeto `0020h` (compartido); DLL con `EIP OBJECT #` ≠ 0 sin `00000004h` o sin `40000000h`; entrada de DLL en un objeto sin `2000h`; tipo de módulo distinto del pedido (EXE o DLL); *forwarder* o entrada de 16 bits en una entrada usada; ordinal privado de DOSCALLS (`0xFF00`–`0xFFFF`) importado. Un módulo, ordinal o nombre inexistente da `NOT_FOUND`.

## Límites fijos

`OS2EXEC_MAX_MODULOS` (32 entradas; al llenarse, `NO_MEMORY`), `OS2EXEC_MAX_INSTANCIAS` (16 por proceso), `OS2EXEC_MAX_DEPS` (16), `OS2EXEC_MAX_OBJETOS` (16), `OS2EXEC_MAX_NOMBRE` (31 caracteres) y `OS2EXEC_MAX_PROCS` (`os2_max_procs` de `servers.toml`, 16; Spec S9, D-199). Superar estos últimos da `QUOTA_EXCEEDED`.

## Terminación de DLL (Spec S13, R1)

`os2exec_detener` es la detención de la fase 1 (D-251, 4 y 5): `task.stop_thread` de cada hilo que no esté libre ni detenido, con el hilo 1 al final, y `time.drop` de su índice de TCB (D-252: sin responder; `NOT_FOUND` es un resultado esperado). Devuelve las fichas de `DosWaitThread` pendientes para descartarlas sin responder y deja los hilos en `OS2EXEC_HILO_DETENIDO`. No incrementa la generación ni libera pila, bloque TIB ni regiones: no es el fin de un hilo (`os2exec_hilo_salir`). `os2exec_reiniciar_uno` reinicia el hilo 1 detenido con `vmctl.epoch_clear` de su ranura, `task.create_thread` sobre la ranura detenida y `task.start_thread`; su `thread_start` siguiente da EIP = `DOS_TERM_ENTRY` (ordinal privado `0xFFF6` de DOSCALLS, en `p->eip_term`, 0 si falta) y ESP = tope de la pila del EXE. `p->llamadas` cuenta las rutinas de inicialización llamadas, incluida la que falló (D-250, 7): `n_init` tras `start_done`, la posición de `hmod` más 1 tras `start_fail` y 0 antes. `os2exec_entrada_de_hmod` da la rutina de entrada de una DLL del registro. La lista y sus fases están en `lib/os2term`, que `lib/os2exec` no enlaza.

## Spec H10, H10b: directories (D-344, 1, 2 and 6)

- A module keeps its drive, its directory within the volume (`dir`, upper
  case, `\` between components) and its file name; its OS/2 path is
  `os2exec_ruta_completa()` (`DosQueryModuleName`, the path after the
  environment). The identity of a module stays its file (D-343, 7).
- `os2exec_buscar_exe()` resolves every candidate with `lib/os2name/os2path`
  against the drives of the caller, and gives the full OS/2 path; the load
  takes that path, a bootfs name of the startup list, or a neutral path.
- The volumes of the letters come from `ops->drive_volume` (the map of the
  image, `gen_drive_volume`), D-288 without one. The entry `.` of LIBPATH is
  the current directory of the process being created
  (`os2exec_config.unidad_actual` and `dir_actual`, the ones of the parent
  at the call).
