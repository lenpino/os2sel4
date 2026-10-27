# Spec SK: nomenclatura `kal42`

- Estado: implementada (27 de octubre de 2026). Aprobada el 21 de octubre de
  2026, después de cerrar ST y su enmienda E1, y antes de S10.
- Depende de: ST cerrada con su enmienda E1 (D-215). Desbloquea: S10 (nace con los nombres nuevos).
- Decisiones aplicables: D-98, D-143, D-181 a D-185, D-214.

SK renombra los identificadores de la capa entre el kernel y las
personalidades con el prefijo `kal42` (D-214). Es un cambio mecánico: no
cambia comportamiento, y la prueba de ello es la comparación sin
diferencias contra la línea base.

## Alcance

- **Capa `kal42`:** `roottask/`; `servers/memory`, `servers/objects`,
  `servers/proc`, `servers/time`, `servers/console`; `lib/srvloop`,
  `lib/transport-sel4`, `lib/clock`, `lib/boot`, `lib/uart`, `lib/sel4arch`,
  `lib/objclient`, `lib/objref`; los stubs de `idl/core/`.
- **Fuera:** `servers/os2`, `lib/os2mem`, `lib/os2exec`, `lib/lx`,
  `lib/guestmem`, `monitor/`, `guest/`, `idl/os2/`, `api/`, los directorios,
  `GEN_`/`gen_`, las variables del build del proyecto (`OS2SEL4_CONFIG`,
  `OS2SEL4_IMAGE`, `OS2SEL4_KERNEL`, `OS2SEL4_CONTAINER`, `OS2SEL4_GCC`,
  `OS2SEL4_READELF` y similares) y el nombre del proyecto.
- Un identificador que use tanto la capa `kal42` como la personalidad
  (por ejemplo, la salida de depuración o la página de arranque) es de la
  capa `kal42`: la personalidad lo usa con el nombre nuevo.

## Reglas de nombres (D-214)

| Clase | Forma |
| --- | --- |
| Implementación en el servidor de una operación de `idl/core/` (hoy `<servicio>_<op>`) | `kal42_ipc_<servicio>_<op>` |
| Tipo o estructura generado de `idl/core/` que hoy no lleva `gen_`/`GEN_` | `kal42_ipc_<servicio>_<nombre>` |
| Cliente (`gen_<servicio>_<op>`), `_defer`/`_reply`, demultiplexor (`gen_<servicio>_demux`) y demás nombres `gen_`/`GEN_` | Sin cambio (espacio del generador, D-214, 4) |
| Función o tipo interno escrito a mano | `kal42_<nombre>` |
| Macro o constante interna | `KAL42_<NOMBRE>` |
| Público (OS Native ABI) | `kal42_` / `KAL42_` en `include/kal42/`; reservado, hoy vacío |
| Destino de CMake de una biblioteca de la capa | `kal42_<biblioteca>` |

Equivalencias principales (la tabla completa la produce R0):

| Antes | Después |
| --- | --- |
| `os2sel4_boot()` | `kal42_boot()` |
| `OS2SEL4_BOOT_*`, `OS2SEL4_PAGE_*` | `KAL42_BOOT_*`, `KAL42_PAGE_*` |
| `OS2SEL4_CLOCK_PAGE` | `KAL42_CLOCK_PAGE` |
| `OS2SEL4_NOTIFY_*`, `OS2SEL4_BADGE_*` | `KAL42_NOTIFY_*`, `KAL42_BADGE_*` |
| `os2sel4_puts`, `os2sel4_put_dec`, `os2sel4_put_hex`, `os2sel4_halt` | `kal42_puts`, `kal42_put_dec`, `kal42_put_hex`, `kal42_halt` |
| `io_write`, `objects_close`, `proc_create`, `time_wait_for` (stubs) | `kal42_ipc_io_write`, `kal42_ipc_objects_close`, `kal42_ipc_proc_create`, `kal42_ipc_time_wait_for` |

Precisión del 27 de octubre de 2026 (pregunta P1 de R0, aprobada por el
usuario): la versión inicial de esta spec pedía `kal42_ipc_` también para el
cliente y el demultiplexor, en contra de D-214 (4), que deja sin cambio el
espacio del generador, y de su propio ejemplo en D-214 (5) (`io_write` →
`kal42_ipc_io_write`, que es la implementación en el servidor). Rige D-214:
el prefijo se aplica solo a los nombres generados de `idl/core/` que hoy no
tienen prefijo.

## Requisitos

0. **R0. Línea base e inventario.** `scripts/ci.sh --run` sobre el último
   commit (ST cerrada) y copia de `out/ci/serial` en `out/baseline-SK/`, con
   el commit. Después, un inventario en `docs/specs/SK.md` («Inventario»):
   cada identificador `os2sel4_*`/`OS2SEL4_*` y cada stub de `idl/core/` con
   su componente, su clase (capa `kal42`, personalidad o build) y su nombre
   nuevo. **Detente y muéstrame el inventario antes de renombrar.**
1. **R1. `stubgen`:** prefijo `kal42_ipc_` para las implementaciones en el
   servidor de las operaciones de `idl/core/` y para los tipos generados de
   `idl/core/` que hoy no llevan `gen_`/`GEN_`; el cliente, `_defer`/`_reply`
   y el demultiplexor conservan sus nombres `gen_` (D-214, 4); `idl/os2/` sin
   cambios; pruebas de `stubgen` actualizadas; llamadas ajustadas.
2. **R2. Identificadores escritos a mano** de la capa según el inventario,
   incluidos los usos desde la personalidad.
3. **R3. Destinos de CMake** de las bibliotecas de la capa.
4. **R4. Regla estática** en `scripts/ci.sh` (prueba del host): ningún
   `os2sel4_`/`OS2SEL4_` en los archivos de la capa `kal42`, salvo las
   variables del build listadas en el inventario; ninguna implementación de
   una operación de `idl/core/` sin `kal42_ipc_`. `include/kal42/` se crea con un
   README que lo reserva para el OS Native ABI.
5. **R5. Cierre:** `ci.sh --run`, `scripts/compare-baseline.py
   out/baseline-SK/serial out/ci/serial` con 0 diferencias y sin máscaras
   nuevas, README de los componentes y `CLAUDE.md` si menciona nombres
   viejos, `docs/arquitectura.md`, «Resultado».

## Criterios de aceptación

1. 0 diferencias contra `out/baseline-SK` en todos los archivos de COM1 y
   COM2, con las máscaras vigentes de ST y sin máscaras nuevas.
2. La regla estática pasa y falla con un identificador viejo agregado a
   propósito (prueba del host).
3. `scripts/ci.sh --run` termina con `ci: OK`.

## Riesgos

- Si un identificador no encaja claramente en una clase, detente y
  pregunta; no lo decidas tú.
- Las decisiones anteriores conservan los nombres históricos (D-214, 5): no
  edites `docs/decisiones.md`.

## Inventario

Tomado en R0 sobre `025f281` con `git ls-files` (sin `docs/`, `out/` ni
`kernel/`) y la salida de `stubgen` en `out/gen/`. «Componente» es donde se
define; «Usos» resume dónde aparece. Clases según las respuestas a P1 a P4
de R0 (27 de octubre de 2026).

### Identificadores escritos a mano de la capa `kal42` (R2)

Todos se definen en `lib/boot/os2sel4_boot.h`, salvo los indicados.

| Antes | Componente | Clase | Después | Usos |
| --- | --- | --- | --- | --- |
| `struct os2sel4_boot`, `os2sel4_boot()` | `lib/boot` | capa `kal42` | `struct kal42_boot`, `kal42_boot()` | capa, `monitor`, `servers/os2`, `lib/os2exec`, `lib/guestmem`, pruebas |
| `os2sel4_tid()` | `lib/boot` | capa `kal42` | `kal42_tid()` | `lib/transport-sel4`, `monitor`, pruebas |
| `os2sel4_thread_main()` | `lib/boot` | capa `kal42` | `kal42_thread_main()` | `monitor`, `test/s3` |
| `os2sel4_thread_entry` (símbolo; la root task lo busca por nombre en `tareas.c`) | `lib/boot/arch/x86_64/thread_entry.S` | capa `kal42` | `kal42_thread_entry` | `roottask`, `lib/CMakeLists.txt` (`--require-defined`), `test/host` (también el prefijo truncado `os2sel4_thread_entr` → `kal42_thread_entr`) |
| `os2sel4_thread_start` | `lib/boot` (`boot.c`, `thread_entry.S`) | capa `kal42` | `kal42_thread_start` | `lib/boot` |
| `os2sel4_puts`, `os2sel4_put_dec`, `os2sel4_put_hex`, `os2sel4_halt` | `lib/boot` (`rt.c`, `boot.c`) | capa `kal42` | `kal42_puts`, `kal42_put_dec`, `kal42_put_hex`, `kal42_halt` | todos los componentes C de tareas, incluida la personalidad |
| `OS2SEL4_BOOT_VERSION`, `OS2SEL4_BOOT_PAGE` | `lib/boot` | capa `kal42` | `KAL42_BOOT_VERSION`, `KAL42_BOOT_PAGE` | `roottask`, `test/host`, `test/s9` |
| `OS2SEL4_ELF_BASE`, `OS2SEL4_ELF_END` | `lib/boot` | capa `kal42` | `KAL42_ELF_BASE`, `KAL42_ELF_END` | `roottask` |
| `OS2SEL4_STACK_BASE`, `OS2SEL4_STACK_STRIDE`, `OS2SEL4_STACK_SIZE`, `OS2SEL4_STACK()`, `OS2SEL4_STACK_TOP()` | `lib/boot` | capa `kal42` | `KAL42_STACK_BASE`, `KAL42_STACK_STRIDE`, `KAL42_STACK_SIZE`, `KAL42_STACK()`, `KAL42_STACK_TOP()` | `roottask` |
| `OS2SEL4_IPC_BASE`, `OS2SEL4_IPC_BUFFER()` | `lib/boot` | capa `kal42` | `KAL42_IPC_BASE`, `KAL42_IPC_BUFFER()` | `lib/boot`, `roottask` |
| `OS2SEL4_CLOCK_PAGE` | `lib/boot` | capa `kal42` | `KAL42_CLOCK_PAGE` | `lib/clock`, `roottask`, `servers/time`, `idl/core/time.toml` (comentario), README, pruebas |
| `OS2SEL4_BOOTFS_BASE` | `lib/boot` | capa `kal42` (la escribe la root task) | `KAL42_BOOTFS_BASE` | `roottask` |
| `OS2SEL4_GUEST_WINDOW` | `lib/boot` | capa `kal42` (la usan root task y memoria; también `lib/guestmem`) | `KAL42_GUEST_WINDOW` | `roottask`, `servers/memory`, `lib/guestmem`, `test/s5` |
| `OS2SEL4_LOAD_WINDOW` | `lib/boot` | capa `kal42` (la mapea memoria; la usa `lib/os2exec`) | `KAL42_LOAD_WINDOW` | `servers/memory`, `lib/os2exec`, `test/s4`, `test/s5` |
| `OS2SEL4_PAGE_MAP`, `OS2SEL4_PAGE_MAP_SIZE`, `OS2SEL4_PAGE_COMMITTED`, `OS2SEL4_PAGE_WRITABLE`, `OS2SEL4_PAGE_BITS()` | `lib/boot` | capa `kal42` (la escribe memoria; la lee `lib/guestmem`) | `KAL42_PAGE_MAP`, `KAL42_PAGE_MAP_SIZE`, `KAL42_PAGE_COMMITTED`, `KAL42_PAGE_WRITABLE`, `KAL42_PAGE_BITS()` | `servers/memory`, `lib/guestmem`, `test/guestmem`, `test/s5` |
| `OS2SEL4_NOTIFY_FAULT`, `OS2SEL4_NOTIFY_PROC`, `OS2SEL4_NOTIFY_BOOT`, `OS2SEL4_NOTIFY_IRQ` | `lib/boot` | capa `kal42` | `KAL42_NOTIFY_FAULT`, `KAL42_NOTIFY_PROC`, `KAL42_NOTIFY_BOOT`, `KAL42_NOTIFY_IRQ` | `roottask`, `servers/proc`, `servers/time`, `servers/os2`, `tools/stubgen/gen_c.py` (comentario generado), pruebas |
| `OS2SEL4_BADGE()`, `OS2SEL4_BADGE_KIND()`, `OS2SEL4_BADGE_PID()`, `OS2SEL4_BADGE_TID()` | `lib/boot` | capa `kal42` | `KAL42_BADGE()`, `KAL42_BADGE_KIND()`, `KAL42_BADGE_PID()`, `KAL42_BADGE_TID()` | `roottask`, `lib/srvloop`, `test/s4`, `test/s5` |
| `OS2SEL4_UART_H` (guarda de inclusión) | `lib/uart/uart.h` | capa `kal42` | `KAL42_UART_H` | — |

### Nombres de archivo (R2; respuesta a P2)

Un archivo de la capa `kal42` cuyo nombre lleva `os2sel4_` se renombra a
`kal42_`; los que nombran el proyecto o el build se conservan.

| Archivo | Clase | Después | Usos |
| --- | --- | --- | --- |
| `lib/boot/os2sel4_boot.h` | capa `kal42` | `lib/boot/kal42_boot.h` (`git mv`) | `#include` en 46 archivos fuera de `docs/`: capa, personalidad, `monitor` y pruebas |
| `scripts/fusion/os2sel4.vmx.in` | build (máquina virtual de B; nombra el proyecto) | sin cambio | `scripts/run-fusion.sh` |

### Destinos de CMake (R3; respuesta a P3)

| Antes | Definición | Clase | Después |
| --- | --- | --- | --- |
| `os2sel4_boot`, `os2sel4_transport`, `os2sel4_srvloop`, `os2sel4_sel4arch`, `os2sel4_uart`, `os2sel4_clock`, `os2sel4_objref`, `os2sel4_objclient` | `lib/CMakeLists.txt` | capa `kal42` (bibliotecas del alcance) | `kal42_boot`, `kal42_transport`, `kal42_srvloop`, `kal42_sel4arch`, `kal42_uart`, `kal42_clock`, `kal42_objref`, `kal42_objclient` |
| `os2sel4_rt` (`lib/boot/rt.c`), `os2sel4_call` (`lib/transport-sel4/call.c`) | `lib/CMakeLists.txt` | capa `kal42` (enteramente de `lib/boot` y `lib/transport-sel4`) | `kal42_rt`, `kal42_call` |
| `os2sel4_guestmem`, `os2sel4_os2mem`, `os2sel4_lx`, `os2sel4_os2exec`, `os2sel4_os2exec_sel4`, `os2sel4_os2tick` | `lib/CMakeLists.txt` | personalidad (`lib/os2tick`: «personalidad OS/2» en su README, D-215) | sin cambio |
| `os2sel4_clients` (clientes generados de `idl/core/` y de `idl/os2/`) | `lib/CMakeLists.txt` | build (mezcla capa y fachada OS/2) | sin cambio |
| `os2sel4_task()`, `os2sel4_cpio()`, `os2sel4_link_rt()`, `os2sel4_task_link()`, `os2sel4_arch_dir()`, `os2sel4_freestanding()`, destino `os2sel4_archive` | `CMakeLists.txt`, `lib/CMakeLists.txt` | build (infraestructura, como las variables; D-214, 4) | sin cambio |

### Build (sin cambio; excepciones de la regla de R4)

| Nombre | Dónde |
| --- | --- |
| `OS2SEL4_CONFIG`, `OS2SEL4_IMAGE`, `OS2SEL4_GEN`, `OS2SEL4_CONTAINER`, `OS2SEL4_READELF`, `OS2SEL4_KERNEL_DIR`, `OS2SEL4_GCC_INCLUDE`, `OS2SEL4_CRT_BEGIN`, `OS2SEL4_CRT_END`, `OS2SEL4_GEN_CLIENTS`, `OS2SEL4_CPIO_OBJECT` | `CMakeLists.txt`, `configs/`, `lib/CMakeLists.txt`, `CMakeLists.txt` de componentes y pruebas, `scripts/`, `build/Dockerfile` |
| `OS2SEL4_BOOT_ARCH`, `OS2SEL4_SEL4ARCH_ARCH`, `OS2SEL4_UART_ARCH`, `OS2SEL4_CLOCK_ARCH`, `OS2SEL4_ROOTTASK_ARCH`, `OS2SEL4_MEMORY_ARCH`, `OS2SEL4_TIME_ARCH` | `CMakeLists.txt` de bibliotecas, componentes y pruebas |
| `OS2SEL4_KERNEL_VERSION` | `roottask/CMakeLists.txt` |
| Definiciones del compilador que vienen del build: `OS2SEL4_CONFIG` (`roottask/main.c`, `test/s*/s*test.c`, `test/st/sttest.c`), `OS2SEL4_KERNEL_VERSION` y `OS2SEL4_IMAGE_S3` (`roottask/main.c`) | `target_compile_definitions` en `lib/CMakeLists.txt` y `roottask/CMakeLists.txt` |
| Funciones `os2sel4_task`, `os2sel4_cpio`, `os2sel4_link_rt`, `os2sel4_task_link`, `os2sel4_arch_dir`, `os2sel4_freestanding`; destinos `os2sel4_archive` y `os2sel4_clients` | ver «Destinos de CMake» |
| `scripts/fusion/os2sel4.vmx.in` | ver «Nombres de archivo» |

### Personalidad (sin cambio)

| Identificador | Componente |
| --- | --- |
| `OS2SEL4_LX_H` (guarda de inclusión) | `lib/lx/lx.h` |
| Destinos de CMake de la personalidad | ver «Destinos de CMake» |

### Código generado de `idl/core/` (R1; respuestas a P1 y P4)

Servicios de `idl/core/`: `console`, `io`, `objects`, `objref`, `proc`,
`proclife`, `task`, `time`, `vm`, `vmctl`.

| Pieza | Antes | Clase | Después |
| --- | --- | --- | --- |
| Implementación en el servidor de cada operación (la llama el demultiplexor) | `<s>_<op>` | capa `kal42` | `kal42_ipc_<s>_<op>` |
| Cliente | `gen_<s>_<op>` | generador (D-214, 4) | sin cambio |
| Respuesta diferida | `gen_<s>_<op>_defer`, `gen_<s>_<op>_reply` | generador | sin cambio |
| Demultiplexor | `gen_<s>_demux` | generador | sin cambio |
| Tipos `os_<t>_t` y `enum os_status` (`include/os_tipos.h`), comunes a `core/` y `os2/` | `os_*` | generador (vocabulario de la IDL), sin cambio (D-214, 4) | sin cambio; la regla de R4 no los revisa |
| Tipos o estructuras propios de un servicio sin `gen_`/`GEN_` | no hay hoy | capa `kal42` | `kal42_ipc_<s>_<nombre>` cuando existan |

Implementaciones que cambian de nombre, por implementador (46 definiciones; 44 nombres, porque `proclife_exit` lo implementan tres servidores):

| Implementador | Operaciones (`<s>_<op>` → `kal42_ipc_<s>_<op>`) |
| --- | --- |
| `roottask/servicio.c` | `task_ready`, `task_create`, `task_create_thread`, `task_start_thread`, `task_quiesce`, `task_destroy`, `task_fault_info`, `task_stats` |
| `servers/console/console.c` | `console_write`, `console_query`, `console_stats`; `io_write`, `io_flush`, `io_seek`, `io_query`; `objref_add`, `objref_drop`, `objref_drop_all` |
| `servers/memory/memory.c` | `vm_reserve`, `vm_commit`, `vm_release`; `vmctl_space_create`, `vmctl_reserve`, `vmctl_commit`, `vmctl_release`, `vmctl_load_map`, `vmctl_load_unmap`, `vmctl_stats`; `proclife_exit` |
| `servers/objects/objects.c` | `objects_install`, `objects_query`, `objects_close`, `objects_stats`; `proclife_exit` |
| `servers/proc/proc.c` | `proc_create`, `proc_terminate`, `proc_exit`, `proc_wait`, `proc_query`, `proc_cancel` |
| `servers/time/time.c` | `time_now`, `time_wait_until`, `time_wait_for`, `time_cancel`, `time_info`; `proclife_exit` |
| Pruebas: `test/host/test_demux.c`, `test/host/test_task_callers.c`, `test/s3/s3echo_mem.c` (`proclife_exit`) | las operaciones de `idl/core/` que implementan |

Servicios `core/` de IDL de prueba (respuesta a P5): el prefijo se aplica a
todo `core/` (D-130: `core/` define la clase del servicio, no su origen), y
las pruebas de `stubgen` ejercitan así el mismo nombre que producción.

| IDL | Implementador | Operaciones (`<s>_<op>` → `kal42_ipc_<s>_<op>`) |
| --- | --- | --- |
| `test/s3/idl/core/` | `test/s3/s3echo_con.c`, `test/s3/s3echo_mem.c` | `echo_con_ping`; `echo_mem_ping`, `echo_mem_pool`, `echo_mem_seen`, `echo_mem_task_caps` |
| `test/host/ejemplo/idl/core/` | `test/host/test_demux.c` | `turno_tomar`, `turno_soltar`, `turno_avisar`; `almacen_reserve`, `almacen_release`, `almacen_echo`, `almacen_touch`; y las copias de servicios reales que implementa |

No cambian los nombres homónimos que no son implementaciones de una
operación: campos de tablas de operaciones (`o->task_create` en
`servers/proc/procesos.h`, `lib/os2exec/os2exec.h`) y funciones estáticas
que los llenan (`lib/os2exec/servicios.c` y `registro.c`, `test/os2exec/falso.c`,
`test/proc/test_procesos.c`, `test/s5/s5test.c`, `test/objects/test_tabla.c`).

### Fuera del alcance de SK, pendiente

Funciones escritas a mano de la capa sin prefijo, declaradas en los
encabezados de sus bibliotecas. SK no las renombra (cubre solo
`os2sel4_*`/`OS2SEL4_*` y las implementaciones de `idl/core/`); ampliar el
alcance requiere una decisión.

| Biblioteca | Funciones |
| --- | --- |
| `lib/clock` | `clock_now`, `clock_read`, `clock_publish`, `clock_scale`, `clock_mult_shift`, `clock_arch_counter` |
| `lib/objclient` | `objclient_init`, `objclient_route`, `objclient_forget`, `objclient_queries` (`objclient_route` y `objclient_forget` se declaran también en `gen_route.h`, generado) |
| `lib/objref` | `objref_init`, `objref_alta`, `objref_baja`, `objref_baja_total`, `objref_validar` |
| `lib/sel4arch` | `sel4arch_elf_machine`, `sel4arch_frame_type`, `sel4arch_page_map`, `sel4arch_page_unmap`, `sel4arch_table_for_lookup`, `sel4arch_table_map`, `sel4arch_table_unmap`, `sel4arch_thread_regs`, `sel4arch_thread_write`, `sel4arch_vspace_assign`, `sel4arch_vspace_type` |
| `lib/srvloop` | `srv_loop`, `srv_notify`, `srv_after_reply`, `srv_defer_init` |
| `lib/transport-sel4` | `transport_encode`, `transport_decode`, `transport_reply_saved` |
| `lib/uart` | `uart_init`, `uart_putc` |

### Pruebas

`test/` no es un componente de la capa ni de la personalidad: sus usos se
renombran con el identificador que usan (`kal42_*` para lo de la capa). Las
variables del build de sus `CMakeLists.txt` no cambian.

## Decisiones de implementación aceptadas

- R1 (`8e53be2`): stubgen elige el nombre de la implementación en una sola
  función (`_nombre_impl` de `gen_c.py`), que usan la declaración del
  `gen_<s>_demux.h` y la llamada del demultiplexor. Se renombraron solo las
  definiciones de implementación (`NOMBRE(const struct gen_caller *caller`); los
  homónimos que no lo son (campos de tablas de operaciones, funciones estáticas
  de `lib/os2exec/` y de las pruebas) y los comentarios históricos no cambian.
  Las firmas se reacomodaron a 120 columnas.

- R2 (`d31ae4d`): `lib/boot/os2sel4_boot.h` pasó a `lib/boot/kal42_boot.h` con `git mv` en el mismo commit que renombró sus macros, así que git ve solo un 37 % de parecido y `git log --follow` no detecta el movimiento con el umbral por omisión. El historial anterior a R2 se ve con `git log --follow -M30% -- lib/boot/kal42_boot.h`. No se separa el movimiento en otro commit: d31ae4d queda como está.
- R3 (`f91a03d`): solo se renombraron los 10 destinos de CMake enteramente de
  la capa; la nota del historial de R2 va en un commit propio (`891baca`).
- R4 (`4d8a83a`): la regla es `scripts/check-kal42.sh`, en `test-host` (y así
  en `scripts/ci.sh`), con el verificador `scripts/check_kal42.py`.
  - Las excepciones son una lista explícita de nombres en
    `scripts/kal42-exceptions.txt` (35: 28 de build y 7 de personalidad), con
    su clase en cada línea (`nombre  # build|personalidad`). Una línea mal
    formada o una excepción sin apariciones es un error, como en la regla de
    portabilidad.
  - Un nombre empieza en el prefijo y llega al final del identificador, así
    que `-D<prefijo>X` y `lib<prefijo>x` se revisan como `<prefijo>X` y
    `<prefijo>x`. El prefijo se revisa en todo el texto (código, comentarios,
    README, CMake, scripts) y en las rutas, fuera de `docs/`, `out/` y
    `kernel/`.
  - Las implementaciones se comprueban sobre el código que genera stubgen en
    un directorio temporal para `idl/` y para las IDL de s3, s9, st y de
    ejemplo: en cada `gen_<s>_demux.h` (declaraciones) y `.c` (llamadas), las
    de un servicio `core/` deben empezar por `kal42_ipc_<s>_` y las de `os2/`
    por `<s>_`, sin `kal42_`.
  - `scripts/check_kal42.py` y `test/host/test_kal42.py` escriben el prefijo
    partido para no contenerlo.

## Resultado

Cerrada el 27 de octubre de 2026 sobre `4d8a83a`.

| Requisito | Commit |
| --- | --- |
| R0. Línea base `out/baseline-SK` (`025f281`) e inventario | `6385e49` |
| R1. Implementaciones de `idl/core/` con `kal42_ipc_` (77 definiciones) | `8e53be2` |
| R2. Identificadores de la capa `kal42_`/`KAL42_` y `lib/boot/kal42_boot.h` | `d31ae4d`, `891baca` |
| R3. Destinos de CMake de la capa | `f91a03d` |
| R4. Regla estática de nombres y `include/kal42/README.md` | `4d8a83a` |
| R5. Cierre: `docs/arquitectura.md` y esta sección | este commit |

Criterios de aceptación:

1. `scripts/compare-baseline.py out/baseline-SK/serial out/ci/serial`:
   30 archivos, 0 con diferencias. Solo se aplicaron las máscaras de S9 que
   ya existían (21 líneas «quitadas», con los mismos conteos en la línea
   base y en la nueva corrida); ninguna máscara nueva. `TIEMPO`
   (`B-s6b.com1.log`) sale igual en sus 707 líneas.
2. La regla estática pasa en el árbol (35 excepciones; 24 a 28 archivos
   generados de `core/` por IDL) y `test/host/test_kal42.py` (13 casos)
   comprueba que detecta un identificador viejo, un nombre de archivo con el
   prefijo y una implementación de `core/` sin `kal42_ipc_`, y que un árbol
   limpio pasa.
3. `scripts/ci.sh --run`: `ci: OK` (test-host, build-A, build-B, run-A en
   QEMU y run-B en VMware Fusion).

Fuera de `docs/` solo quedan `os2sel4_`/`OS2SEL4_` en los 35 nombres de las
excepciones. `docs/decisiones.md`, las specs anteriores y las bitácoras
conservan los nombres históricos (D-214, 5). Quedan pendientes, fuera del
alcance de SK, las funciones escritas a mano sin prefijo (ver «Fuera del
alcance de SK, pendiente»).
