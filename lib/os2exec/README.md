Carga y ciclo de vida de los procesos OS/2 (Spec S6b; D-148 a D-157), común al servidor OS/2 y a `s4test` (D-154). C autónomo, sin seL4, probado en el host (`test/os2exec/`).

- `os2exec.h`: interfaz. Los servicios del núcleo (`vmctl` y el *bootfs*) llegan en `struct os2exec_ops`, que en el host es falsa (como D-52).
- `arranque.h`: bloque de arranque privado entre `os2exec` y el trampolín de DOSCALLS (D-150; sus desplazamientos se repiten en `guest/doscalls/arranque.inc` y una prueba los compara), bloque TIB por hilo (TIB y TIB2 en `0x30` bytes con la cola en cero, D-40, D-41, D-151, D-165), GDT por hilo (D-131), bloque por hilo de la paginación del invitado y página de memoria local (S10; D-205, D-206) y unidad de la ruta (D-152).
- `proceso.c` (R4): secuencia de creación (S8, «Secuencias de la personalidad»), bloque TIB, bloque de D-38 (ruta completa y `argv0` = nombre invocado, D-169), bloque de arranque, `thread_start`, `start_fail`, `start_done` y terminación (D-133).
- `servicios.c` y `servicios.h` (R7): `os2exec_ops_sel4`, los servicios de `struct os2exec_ops` sobre seL4 (clientes generados de `task`, `vmctl` y `objects`, ventana de carga de D-82 y *bootfs* con el lector CPIO de la root task). Los usan el servidor OS/2 y `s4test`; no entran en las pruebas del host.
- `registro.c` (R3): registro global de módulos (D-148, D-157), instancias por proceso, búsqueda en la raíz del *bootfs* sin distinguir mayúsculas (D-149), resolución de importaciones por ordinal, por nombre y constantes absolutas (D-42, con `gen_constants`), rechazos de D-148 y D-150, reservas, páginas y fixups sobre `lib/lx`. Desde S10 (R6b; D-237), cada módulo conserva al registrarse la tabla de sus objetos LX (base, vsize, indicadores 0001h, 0002h y 0004h y fin del objeto), los objetos del EXE quedan descritos en la arena con su vsize y sus indicadores LX, y `os2exec_consultar_mem` resuelve `os2mem.query` (`DosQueryMem`) con la arena del proceso y los objetos de sus DLL, que llevan `PAG_SHARED` por clase; fuera de todo objeto da 487, y con `pcb` = 0, 87.

## Registro e instancias

- Una entrada por módulo distinto, por su ruta canónica (mayúsculas; un módulo importado `X` se busca como `X.DLL`).
- Una DLL recibe en su primera carga una región de la arena compartida (`lib/os2mem`, `arena_global_asignar`) que conserva la disposición relativa de sus objetos: un único `delta` la reubica. La dirección no se reutiliza en la sesión y la entrada sobrevive con `instancias` = 0; una recarga usa la misma base.
- El EXE se registra sin dirección global: se ubica en sus bases de enlace con reservas exactas de `lib/os2mem` en la arena privada del proceso, atada al piso global.
- Orden de carga: recorrido en profundidad desde el EXE por la tabla de módulos importados; un módulo ya instanciado no se recarga (se admiten ciclos). El orden de inicialización es el inverso (*Control Program API*, p. 10).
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
4. `os2exec_terminar(p, motivo, codigo)`: `proc.terminate` (que ejecuta `task.quiesce` → `proclife.exit` de `objects` y memoria → `task.destroy`, Spec S9) y, cuando responde, `os2exec_descargar`. Los procesos se crean con `proc.create`; un fallo después de crear el proceso lo termina con `START_FAILED`.

El bloque de arranque es memoria no confiable del invitado: el servidor no deduce estado leyéndolo.

## Rechazos (estado `INVALID_ARGUMENT`)

Objeto `0020h` (compartido); DLL con `EIP OBJECT #` ≠ 0 sin `00000004h` o sin `40000000h`; entrada de DLL en un objeto sin `2000h`; tipo de módulo distinto del pedido (EXE o DLL); *forwarder* o entrada de 16 bits en una entrada usada; ordinal privado de DOSCALLS (`0xFF00`–`0xFFFF`) importado. Un módulo, ordinal o nombre inexistente da `NOT_FOUND`.

## Límites fijos

`OS2EXEC_MAX_MODULOS` (32 entradas; al llenarse, `NO_MEMORY`), `OS2EXEC_MAX_INSTANCIAS` (16 por proceso), `OS2EXEC_MAX_DEPS` (16), `OS2EXEC_MAX_OBJETOS` (16), `OS2EXEC_MAX_NOMBRE` (31 caracteres) y `OS2EXEC_MAX_PROCS` (`os2_max_procs` de `servers.toml`, 16; Spec S9, D-199). Superar estos últimos da `QUOTA_EXCEEDED`.
