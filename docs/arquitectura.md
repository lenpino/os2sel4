# Arquitectura (estado al 2 de noviembre de 2026)

Vista resumida de las decisiones D-01 a D-164. La fuente de verdad sigue siendo
`docs/decisiones.md`; si este documento la contradice, prevalece el registro.

## Visión y contratos (capítulo 4)

![Capas y contratos](arquitectura/capas-contratos.svg)

- El producto es un sistema operativo de 64 bits con compatibilidad OS/2,
  con servicios internos nativos y subsistemas encima, como en NT (D-96, D-97).
- Dos contratos sobre los mismos servicios: el OS Native ABI, una biblioteca
  estable para ELF64 en x86-64 y ARM64 (D-98), y el ABI de compatibilidad
  OS/2, definido por comportamiento observable (D-99,
  `docs/contratos/ejecucion-os2.md`). El IPC generado es interno.
- VT-x queda confinado a la capa de ejecución; AMD y ARM64 son limitaciones
  conocidas para OS/2 (D-100, D-120).
- Servicios internos: tipos semánticos de 64 bits, estados neutros, handles
  híbridos, servidor de procesos, memoria en cuatro partes y nombres
  jerárquicos (D-109 a D-121, `docs/contratos/servicios-internos.md`).
- IDL revisada en el punto 4 (D-122 a D-134), implementada en S8.
- Portabilidad: solo la capa de ejecución OS/2 y el código bajo `arch/<arch>/`
  de cada componente pueden depender de x86; se verifica con una regla
  estática sin excepciones en `scripts/ci.sh` (D-143 a D-146, D-180 a
  D-185). El build AArch64 está diferido (D-180).
- Nomenclatura `kal42` (D-214, Spec SK): la capa entre el kernel y las
  personalidades (root task, servidores neutros, bibliotecas que no son de
  OS/2 y servicios de `idl/core/`) usa `kal42_`/`KAL42_` en lo interno escrito
  a mano y `kal42_ipc_<servicio>_<op>` en las implementaciones de
  `idl/core/`; `include/kal42/` queda reservado para el OS Native ABI. La
  fachada y la capa de ejecución OS/2, el generador (`gen_`, `GEN_`) y las
  variables del build conservan sus nombres; la regla estática
  `scripts/check-kal42.sh` lo verifica.
- Hito 5: un proceso multihilo con DLL de usuario, memoria y archivos sobre un
  servidor `files` en RAM, en B y en C (D-139 a D-142).
- Configuración C: PC Intel real dedicado con dos UART, arranque por USB y
  captura serie desde el iMac; plan con equipo pendiente (D-135 a D-138).
- Genode se descarta como marco y queda como referencia (enmienda de D-09).

## Servicios núcleo v1 (S8)

![Servicios núcleo v1 y fachada OS/2](arquitectura/servicios-s8.svg)

- IDL dividida en `idl/core/` e `idl/os2/`; palabras de mensaje de 64 bits,
  tipos semánticos distintos y estados neutros traducidos a APIRET en el mapa
  (D-127 a D-130).
- Servicio `objects`: tablas de handles por proceso. Cada referencia se
  registra en su servidor dueño con `objref`, que la valida sin consultar a
  `objects` en cada operación; el cliente enruta con una caché (D-122 a
  D-124).
- `io` es un protocolo que implementan los dueños; la consola es el primero.
  `DosWrite` va del monitor a la consola en una sola IPC (D-125, D-126).
- Memoria neutra (`vm`, `vmctl`) con dos backends: invitado (EPT) y nativo
  (VSpace de la tarea en `0x50_0000_0000`); arenas, regla de 64 KB, `PAG_*`
  y GDT en la fachada (`lib/os2mem/`). `DosAllocMem` pasa por la fachada
  (D-131).
- `procid` con generación; terminación orquestada por la personalidad hasta
  el servidor de procesos (D-132, D-133). Desde S9 la coordina `proc`:
  `task.quiesce`, `proclife.exit` de `objects` y memoria, y `task.destroy`
  (D-197, D-198).
- Dos clientes de prueba (D-101): la fachada OS/2 en B (`test-s4.sh`, casos 1
  a 17) y un proceso nativo en A y B (`test-s8.sh`). Las decisiones de
  implementación están en `docs/specs/S8.md`.

## Servicio de tiempo (ST)

- `time` es el primer servidor del arranque y no llama a ninguno (D-188,
  D-201). `instant` son los nanosegundos desde la calibración: el TSC
  calibrado contra el canal 2 del PIT; los plazos los da el canal 0 en modo
  *one-shot*, con su IRQ por el IOAPIC (pin 2 en QEMU y Fusion), en
  `servers/time/arch/x86_64/` (D-189).
- Hora mapeada: la root task crea la página de hora antes del primer
  servidor y la mapea con escritura en `time` y en solo lectura en toda tarea,
  en `KAL42_CLOCK_PAGE` (`0x7FFFE000`). `lib/clock` calcula `clock_now()`
  sin IPC con un protocolo de secuencia (D-190).
- `wait_until` y `wait_for` son respuestas diferidas (D-200) en una cola de
  plazos; `cancel` responde `INTERRUPTED`; `proclife.exit` descarta las
  esperas del proceso sin responder (`gen_defer_drop`), con `exit_order` 0.
- Fachada OS/2 (D-191, D-215): granularidad histórica en la personalidad, con
  una cuadrícula de tics virtual (`lib/os2tick`, T = 31,0 ms de
  `os2_timer_interval`); `time` y `lib/clock` conservan su resolución.
  `DosSleep(ms)` con ms > 0 va del mapa a `time.wait_until` sin pasar por el
  servidor OS/2, con el vencimiento en el primer tic estrictamente posterior a
  `ahora + ms` (conversión `monitor.tick_deadline`); `DosSleep(0)` es la acción
  local `monitor.yield`; el servidor OS/2 informa en `QSV_MS_COUNT` los ms del
  último tic. Temporizadores de la API y
  hora civil quedan fuera (D-192). Las decisiones de implementación están en
  `docs/specs/ST.md`.

## Servidor OS/2 (S6b)

- El servidor `os2` lanza en serie la lista `startup` de `servers.toml` con
  `os2_exec` y registra en COM2 el PID y el motivo de cada fin (D-147, D-155).
- `lib/os2exec/`, común al servidor y a `s4test` (D-154): registro global de
  módulos con direcciones de la arena compartida que no se reutilizan en la
  sesión e instancias por proceso; los fixups dan los mismos bytes en todo
  proceso (D-148, D-157). DOSCALLS se carga siempre, aunque el EXE no la
  importe.
- Arranque: un bloque privado y no confiable entre `os2exec` y el trampolín
  de DOSCALLS inicializa las DLL y entra al EXE según D-37; el servidor
  valida `start_fail` y `start_done` con su propia copia (D-150 a D-152).
- Terminación con la secuencia neutra de D-133 por `DosExit`, excepción o
  inicialización fallida (295).
- `test-s6b.sh B`: `hello.exe` tres veces, un invitado que vuelca su estado
  de entrada, una DLL cuya inicialización falla y un módulo ausente, sin
  fugas (D-156). Las decisiones de implementación están en
  `docs/specs/S6b.md`.

## Hilos y memoria (S10)

- **Paginación por hilo (D-205).** El invitado corre con paginación de
  identidad y sin PAE. CR3 apunta al directorio de un bloque por hilo en
  `0xF400_0000 + tid × 0x4000` (directorio, tabla y frame de memoria local),
  que la fachada reserva como región `internal` de `vmctl` y el monitor
  escribe una sola vez antes de la primera entrada. La protección sigue
  siendo solo de la EPT. La página `0x1BC0_0000` se traduce al frame de cada
  hilo; es la memoria local de hilo de `DosAllocThreadLocalMemory`, local en
  DOSCALLS desde `0x1BC0_0030` (D-193, D-206).
- **EPT y recuperación de frames (D-212, D-213).** Después de desmapear
  frames, memoria vuelve a mapear un frame centinela para forzar el
  `invept` que seL4 16.0.0 no hace. Un frame liberado no vuelve al pool
  mientras un tramo del monitor pueda leerlo: el monitor abre una época por
  segmento de validación y copia (`lib/epoch`, neutra), y memoria recupera
  los frames retirados cuando ninguna ranura `S[k]` los alcanza (D-207).
- **Presupuestos (D-211).** `[memory_policy]` fija la reserva crítica, la
  cuota por espacio y la reserva de ranuras; agotarlas da `NO_MEMORY` (8 en
  la fachada).
- **Hilos (D-208 a D-210).** El servidor OS/2 lleva el registro de hilos de
  cada proceso. `DosCreateThread` reserva la pila, el bloque TIB y el bloque
  por hilo, y la root task crea o reutiliza el TCB con su vCPU; el trampolín
  de DOSCALLS entra a `pfn` y llama a `DosExit(EXIT_THREAD)` al retornar.
  `DosWaitThread` es una respuesta diferida (D-200) con un banco de
  `os2_max_procs × (max_threads − 1)` fichas que calcula `stubgen`.
  `DosExit(EXIT_THREAD)` detiene el hilo con `task.stop_thread`, responde
  sus esperas, libera sus regiones y deja la ranura lista para reutilizarse
  sin crear objetos. El último hilo, o el hilo 1, termina el proceso.
- Límites: 15 hilos por proceso (`max_threads` − 1, 164 al agotarse) y un
  solo núcleo (`KernelMaxNumNodes` = 1). Las decisiones de implementación y
  los costos medidos están en `docs/specs/S10.md`, «Resultado».

## Ejecución del MVP

![Arquitectura de ejecución del MVP](arquitectura/ejecucion-mvp.svg)

- Un proceso OS/2 es una tarea seL4; cada hilo es un TCB con vCPU que alterna
  entre invitado y monitor, y los hilos comparten la EPT (D-08, D-11).
- El invitado ejecuta código LX de 32 bits sin kernel invitado: `hello.exe`,
  `DOSCALLS.DLL` (stubs y trampolín, D-28) y `NLS.DLL` (D-46). Usa la GDT y la
  LDT del monitor y el TIB en `0x150B` (D-17, D-20, D-40).
- El monitor VT-x, uno por proceso, traduce cada `VMCALL` a IPC de seL4. El
  badge del endpoint identifica PID y TID (D-13, D-18, D-22).
- Los servidores son tareas nativas en C: OS/2 (loader LX y `DosExecPgm`,
  D-14, D-26), memoria (EPT, arenas, ventana de 64 KB, D-16, D-24) y consola
  sobre puerto serie (D-36).
- La root task es un gestor de tareas neutral, dueña del Untyped, para ambas
  personalidades (D-09, D-12). Los procesos nativos de 64 bits llegan después
  del MVP (D-08).
- Base: seL4 x86_64 con VT-x sobre VMware Fusion con VT-x y EPT virtualizados;
  QEMU sirve para pruebas sin VT-x (D-06).

### Recorrido de una llamada

1. `hello.exe` llama a `DosWrite` en `DOSCALLS.DLL`.
2. El stub ejecuta `VMCALL` con EAX = (id de DLL << 16) | ordinal y EDX con el
   puntero a los argumentos (D-22).
3. El monitor lee los argumentos sin copias, obtiene el dueño del handle de
   su caché de rutas y envía `io.write` por IPC al servidor de consola, que
   valida la referencia (D-122, D-123; desde S8).
4. La respuesta vuelve en EAX.

Excepción: las APIs locales se resuelven en la DLL del invitado sin `VMCALL`,
como `DosQueryDBCSEnv` en `NLS.DLL` (D-43 enmendada, D-46).

## Root task (S3)

![Root task, servidores y proceso OS/2](arquitectura/root-task-s3.svg)

- Los servidores y los archivos del invitado viajan en un CPIO incrustado en
  la root task; se lanzan en orden memoria, consola, OS/2 (D-53).
- La root task conserva el Untyped de los objetos de control; memoria recibe
  un *pool* para los frames del invitado y la EPT (D-54).
- La root task crea los endpoints y acuña badges `tipo | PID | TID` por hilo
  (D-55); expone el servicio `task` al servidor OS/2, sin pasar caps por IPC
  (D-56); la tabla de servidores la genera `stubgen` (D-57).
- Los fallos llegan a la root task, que avisa a la personalidad dueña; la
  terminación revoca el Untyped propio de cada tarea (D-58).

## Memoria del invitado (S5)

![Espacio lineal del invitado y ventanas](arquitectura/memoria-invitado-s5.svg)

- El invitado corre sin paginación: la dirección lineal es la física del
  invitado y la EPT da toda la protección (D-75). La fachada pone la arena
  privada desde `0x10000` hacia arriba y la compartida desde `0x2000_0000`
  hacia abajo, en reservas de 64 KB, y reserva la GDT por hilo en solo
  lectura en `0xF000_0000 + tid × 0x2000` (D-76, D-80, D-81, D-131).
- El servidor de memoria crea y mapea cada frame en la EPT del proceso y en
  la ventana host de su tarea (`0x10_0000_0000`); la personalidad escribe el
  contenido inicial por la ventana de carga (`0x20_0000_0000`) y el monitor
  escribe la GDT por la ventana host (D-77, D-82, D-83).
- Desde S8, servicios `vmctl` (personalidad) y `vm` (procesos nativos), sin
  política OS/2; `space_destroy` va entre `objects.proc_exit` y
  `task.destroy` (D-84, D-131, D-133). Ver `servers/memory/README.md`.

## Monitor VT-x (S4)

![Bucle de salidas del monitor](arquitectura/monitor-s4.svg)

- Cada hilo OS/2 pide a la personalidad su estado inicial
  (`os2proc.thread_start`), escribe su GDT por la ventana host y el VMCS con
  la cap de su vCPU, y entra al invitado sin paginación con *unrestricted
  guest* (D-75, D-87, D-88, D-90, D-95).
- `VMCALL` se despacha con la tabla generada; `CPUID` se atiende en el
  monitor; las excepciones y las violaciones de EPT llegan a la personalidad
  con `os2proc.exception` y el hilo no vuelve al invitado (D-89 a D-91). Un
  error interno de un servicio del núcleo llega igual, con `kind` = 5 (D-92,
  D-128). Las APIs de handles se enrutan con la caché de `lib/objclient/`
  (D-123).
- Los argumentos se validan con el mapa de páginas que mantiene memoria y se
  leen por la ventana host, sin copia entre tareas (D-86, D-94). Ver
  `monitor/README.md`.

## Generación de código en build (S2)

![Generación de código con stubgen](arquitectura/generacion-stubs.svg)

`stubgen` (Python, solo build) lee la IDL de servicios internos y el mapa de
la API OS/2, ambos en TOML (D-30, D-31). Genera los stubs del invitado, la
tabla de despacho del monitor (D-23), los stubs cliente y demultiplexores con
validación de punteros obligatoria (D-32) y las pruebas en el host.

## Estado

| Componente | Estado |
| --- | --- |
| Entorno de build, seL4 en Fusion y QEMU, root task de humo con sonda VT-x, `hello.exe` | Implementado (S1) |
| `stubgen`, DOSCALLS de prueba | Implementado (S2, con la enmienda S3) |
| Root task completa, transporte básico y bucle de servidor, probados con servidores de eco | Implementado (S3) |
| Consola sobre COM1; kernel y depuración en COM2 (D-59 a D-66), probada con procesos nativos | Implementado (S7) |
| Parser LX en el host (`lib/lx`, `lxdump`; D-67 a D-74) | Implementado (S6a-1); S6a-2 (EXEPACK:2) en esbozo |
| Memoria del invitado: servidor de memoria con EPT, ventana host y ventana de carga (D-75 a D-85), probado con una personalidad de prueba | Implementado (S5) |
| Monitor VT-x: estado inicial del vCPU, GDT, bucle de salidas, despacho de `VMCALL` y acceso validado a la memoria del invitado (D-86 a D-95); hito 3 en B | Implementado (S4) |
| Contratos: ejecución OS/2 y servicios internos (D-96 a D-121) | Aprobados; IDL revisada (D-122 a D-134) |
| Servicios núcleo v1: IDL nueva, `objects`, `io`, memoria neutra con backend nativo, caché de rutas (D-122 a D-134) | Implementado (S8) |
| Servidor OS/2: registro global de módulos, trampolín y `os2_exec` (D-147 a D-157); `hello.exe` imprime y termina | Implementado (S6b); hito 4 en B |
| Configuración C (hardware Intel real; D-135 a D-138) | Plan; equipo pendiente |
| Laboratorio S0: sondas duales en ArcaOS (D-158 a D-164) | Spec S0 redactada |
| Servidor de procesos `proc`, respuesta diferida y servidor OS/2 en bucle único (D-196 a D-202) | Implementado (S9): `create`, `terminate`, `exit`, `wait` diferida, `query` y `cancel`; `proclife` en `objects` y memoria; `boot_task` lanzados por `proc`; `callers` y grafo de `calls` en `stubgen`; procesos OS/2 creados y terminados por `proc`, en serie o en paralelo hasta `os2_max_procs` = 16 |
| Servicio de tiempo `time`, hora mapeada y `DosSleep` (D-187 a D-192) | Implementado (ST): TSC calibrado con el PIT, plazos por el canal 0 y el IOAPIC, página de hora y `lib/clock`, `wait_until`, `wait_for`, `cancel`, `info` y `proclife`; `DosSleep` declarativo con `monitor.yield`; desde la enmienda E1 (D-215), cuadrícula de tics de 31 ms para `DosSleep` y `QSV_MS_COUNT`; sonda dual `TIEMPO` |
| Hilos y memoria: paginación por hilo, centinela de la EPT, épocas, presupuestos, memoria local de hilo, `DosQueryMem` y las API de hilos (D-193, D-205 a D-213, D-237) | Implementado (S10): `DosCreateThread`, `DosResumeThread` (limitada), `DosWaitThread`, `DosExit(EXIT_THREAD)` con reutilización de ranuras, `DosAllocThreadLocalMemory` y `DosFreeThreadLocalMemory`; sondas duales `TLM`, `HILOS` y `QUERYMEM` |
| Portabilidad: regla estática, `arch/` y build AArch64 (D-143 a D-146, D-180 a D-185) | Implementado (SP): `lib/sel4arch/` y `arch/x86_64/` de la root task, `lib/boot`, `lib/uart` y memoria; regla ampliada (D-183) con la lista de excepciones vacía; `scripts/ci.sh` y `ci.sh --run`. Build AArch64 diferido (D-180) |
