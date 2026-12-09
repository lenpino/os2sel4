# Arquitectura (estado al 15 de noviembre de 2026)

Vista resumida de las decisiones D-01 a D-244. La fuente de verdad sigue siendo
`docs/decisiones.md`; si este documento la contradice, prevalece el registro.

Los diagramas de este documento muestran el estado vigente. Los que llevan el
número de una spec (`root-task-s3.svg`, `monitor-s4.svg`,
`memoria-invitado-s5.svg`, `servicios-s8.svg`) y `ejecucion-mvp.svg` muestran
el estado de esa spec o del MVP, y no se actualizan.

## Visión y contratos (capítulo 4)

![Capas y contratos](arquitectura/capas-contratos.svg)

- El producto es un sistema operativo de 64 bits con compatibilidad OS/2,
  con servicios internos nativos y subsistemas encima, como en NT (D-96, D-97).
- Dos contratos sobre los mismos servicios: el OS Native ABI, una biblioteca
  estable para ELF64 en x86-64 y ARM64 (D-98), y el ABI de compatibilidad
  OS/2, definido por comportamiento observable (D-99,
  `docs/contratos/ejecucion-os2.md`). El IPC generado es interno.
- OS/2 PPC es la guía arquitectónica. Toda decisión nueva se evalúa además
  por su costo de extensión a otras arquitecturas (AMD64, ARM, RISC-V) y a
  una API OS/2 de 64 bits que extienda la de 32 bits: simplicidad hoy, sin
  hipotecar el mañana (D-186, precisión del 1 de noviembre de 2026).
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
- Nomenclatura `kal42` (D-214, D-229, Spec SK): la capa entre el kernel y las
  personalidades (root task, servidores neutros, bibliotecas que no son de
  OS/2 y servicios de `idl/core/`) usa `kal42_`/`KAL42_` en lo interno escrito
  a mano y `kal42_ipc_<servicio>_<op>` en las implementaciones de
  `idl/core/`; `include/kal42/` queda reservado para el OS Native ABI. La
  fachada y la capa de ejecución OS/2, el generador (`gen_`, `GEN_`) y las
  variables del build conservan sus nombres; la regla estática
  `scripts/check-kal42.sh` lo verifica.
- Hito 5: un proceso multihilo con DLL de usuario, memoria y archivos sobre un
  servidor `files` en RAM, en B y en C (D-139 a D-142, D-226 a D-228); aceptado
  en B con H5b y abierto en C (D-257).
  Orden de las specs que faltan: SQ → SM → S13 → H5a → S11 → corrección
  de S11 → S12 → corrección de bugs → H5b (D-225, modificada por D-230 y su
  precisión del 10 de noviembre de 2026; H5a antes de diseñar S12, D-226).
  Los bugs los anota un agente de revisión en `docs/revision-bugs/`; los que
  afectan a mecanismos de los que depende la spec siguiente se corrigen antes
  de su línea base (BUG-004 a BUG-007, antes de S12) y los demás, justo antes
  de H5b.
- Hito 6: consola de texto (D-260 a D-279), cerrado en B el 23 de noviembre de 2026. API de VIO y KBD de 32 bits con el
  contrato de 32TEXT y PPC, en el módulo `TEXT32.DLL` con los ordinales de
  `os2char2.lib` (D-268), y shims de 16 bits de OS/2 para Intel 4.5 generados
  sin lógica (D-02, D-261); `console` pasa a servidor neutral de sesión de
  texto con búfer de celdas (D-263). Dos etapas (D-262). Los procesos pasan al
  hito 7 (D-260). Specs: `docs/specs/H6.md` (etapa 1) y `docs/specs/H6b.md`
  (etapa 2, shims de 16 bits).
- Configuración C: PC Intel real dedicado con dos UART, arranque por USB y
  captura serie desde el iMac; plan con equipo pendiente (D-135 a D-138).
- Genode se descarta como marco y queda como referencia (enmienda de D-09).

## Ejecución

![Arquitectura de ejecución](arquitectura/ejecucion.svg)

- Un proceso OS/2 es una tarea seL4; cada hilo es un TCB con vCPU que alterna
  entre invitado y monitor. Los hilos comparten la EPT y cada uno tiene su
  propia paginación de identidad (D-08, D-11, D-205).
- El invitado ejecuta código LX de 32 bits sin kernel invitado: el EXE y sus
  DLL, `DOSCALLS.DLL` (stubs, trampolín de arranque, entrada de hilos y APIs
  locales como la memoria local de hilo; D-28, D-43, D-193) y `NLS.DLL`
  (D-46). Usa la GDT por hilo del monitor y el TIB en FS `0x150B` (D-17,
  D-40, D-165); la LDT todavía no existe (D-205).
- El monitor VT-x corre en cada TCB del proceso y traduce cada `VMCALL` a IPC
  de seL4. El badge del endpoint identifica PID y TID (D-13, D-18, D-22,
  D-55).
- Los servidores son tareas nativas en C y arrancan en el orden de
  `idl/servers.toml`: `time`, memoria, `objects`, `proc`, consola y servidor
  OS/2 (D-53, D-188, D-197).
- Los procesos nativos de 64 bits usan los mismos servicios (D-98, D-101;
  S8 y S9).
- Base: seL4 x86_64 16.0.0 con VT-x y un solo núcleo, sobre VMware Fusion con
  VT-x y EPT virtualizados; QEMU sirve para las pruebas sin VT-x (D-06).

### Recorrido de una llamada

1. La aplicación llama a `DosWrite` en `DOSCALLS.DLL`.
2. El stub ejecuta `VMCALL` con EAX = (id de DLL << 16) | ordinal y EDX con el
   puntero a los argumentos (D-22).
3. El monitor valida y lee los argumentos por la ventana host, sin copia
   entre tareas, dentro de un tramo de época que cierra antes de la IPC
   (D-94, D-207, D-213). Obtiene el dueño del handle de su caché de rutas y
   envía `io.write` por IPC al servidor de consola, que valida la referencia
   (D-122, D-123).
4. La respuesta vuelve en EAX; las salidas se escriben en un tramo nuevo.

Desde S11, si `DosWrite` lleva más de 440 bytes, el monitor copia los datos
a la ventana de transferencia de su hilo, en trozos de hasta 16 KB, y la
consola los lee en su propia vista de esa ventana (D-220 a D-224, D-253).

Excepción: las APIs locales se resuelven en la DLL del invitado sin `VMCALL`,
como `DosQueryDBCSEnv` en `NLS.DLL` y `DosAllocThreadLocalMemory` en
`DOSCALLS.DLL` (D-43 enmendada, D-46, D-193). `DosSleep(0)` es una acción
local del monitor (D-191).

## Servidores y arranque

![Servidores y llamadas](arquitectura/servidores.svg)

- **Root task (S3).** Los servidores y los archivos del invitado viajan en un
  CPIO incrustado; la root task los lanza en el orden de `servers.toml` y
  cada uno confirma con `task.ready` (D-53). Conserva el Untyped de los
  objetos de control y entrega a memoria un *pool* (D-54). Crea los endpoints
  y acuña los badges `tipo | PID | TID` (D-55). Su servicio `task` es la
  única vía para crear tareas e hilos: `create`, `quiesce` y `destroy` los
  usa `proc`, y la personalidad crea, arranca y detiene hilos
  (`create_thread`, `start_thread`, `stop_thread`) (D-56, D-197, D-208). La tabla de
  servidores la genera `stubgen` (D-57). Los fallos llegan a la root task,
  que avisa al dueño del proceso (D-58, D-197).
- **Procesos (S9).** `proc` crea, termina y espera procesos y lanza los
  `boot_task` (D-197). La terminación sigue `task.quiesce`, `proclife.exit`
  en orden (`time`, `objects`, memoria) y `task.destroy`; la personalidad
  libera su propio estado cuando `proc.terminate` responde (D-198).
- **Respuesta diferida (D-200).** Una operación `deferred` guarda al llamador
  en un banco fijo con fichas con generación. `time` y `proc` declaran el
  suyo; el del servidor OS/2 lo calcula `stubgen` como `os2_max_procs ×
  (max_threads − 1)` (D-209).
- **Servicios núcleo v1 (S8).** IDL dividida en `idl/core/` e `idl/os2/`;
  palabras de mensaje de 64 bits, tipos semánticos y estados neutros
  traducidos a APIRET en el mapa (D-127 a D-130). `objects` lleva las tablas
  de handles por proceso; cada referencia se registra en su servidor dueño
  con `objref`, y el cliente enruta con una caché (D-122 a D-124). `io` es un
  protocolo que implementan los dueños; la consola es el primero (D-125,
  D-126). Memoria es neutra (`vm`, `vmctl`) con backends invitado (EPT) y
  nativo; la política OS/2 está en la fachada `lib/os2mem/` (D-131).
- Dos clientes de prueba (D-101): la fachada OS/2 en B y un proceso nativo en
  A y B. Las decisiones de implementación están en `docs/specs/S8.md` y
  `docs/specs/S9.md`.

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

## Servidor OS/2 (S6b, S9 y S10)

- El servidor `os2` lanza la lista `startup` de `servers.toml` con `os2_exec`,
  en serie o en paralelo hasta `os2_max_procs` = 16, crea cada proceso con
  `proc` y registra en COM2 el PID y el motivo de cada fin (D-147, D-155,
  D-199). Atiende todo en un bucle único (D-201).
- `lib/os2exec/`, común al servidor y a `s4test` (D-154): registro global de
  módulos con direcciones de la arena compartida que no se reutilizan en la
  sesión e instancias por proceso; los fixups dan los mismos bytes en todo
  proceso (D-148, D-157). DOSCALLS se carga siempre, aunque el EXE no la
  importe. Desde S10 lleva también el registro de hilos de cada proceso,
  con el par (índice de TCB, TID) (D-208).
- Arranque: un bloque privado y no confiable entre `os2exec` y el trampolín
  de DOSCALLS inicializa las DLL y entra al EXE según D-37; el servidor
  valida `start_fail` y `start_done` con su propia copia (D-150 a D-152).
- Terminación con la secuencia de D-198 por `DosExit`, excepción o
  inicialización fallida (295). Las decisiones de implementación están en
  `docs/specs/S6b.md`, `S9.md` y `S10.md`.

## Semáforos mutex y alarma (SM)

- `lib/os2sem` es C neutro, independiente del ABI de 32 bits: el HMTX es
  opaco, `(generación << 16) | (índice + 1)`, y el dueño y las esperas se
  guardan por valor (PID, TID y generación del registro del hilo), nunca como
  punteros (D-219). Lo específico del ABI (el cálculo del plazo) vive solo en
  `monitor.sem_deadline` y en el mapa (D-247). El servidor OS/2 la usa en su
  bucle único (D-201): una espera es una respuesta diferida (D-200) y quien
  libera responde a la espera que recibe el mutex. El orden de entrega es FIFO
  solo de forma provisional (D-217).
- Plazos (D-218, D-247): `monitor.sem_deadline` convierte 0 en inmediato,
  `0xFFFFFFFF` en indefinido y otro valor en `ahora + n` ms exactos, sin la
  cuadrícula de tics de `DosSleep`. Los plazos pertenecen a las esperas. El
  servidor mantiene una sola alarma en `time.alarm` (una ranura por servidor
  cliente, 0 la cancela, un instante pasado señala de inmediato), siempre en el
  plazo finito más próximo y cancelada si no hay esperas con plazo. El aviso
  llega por `transport_signal` de `lib/transport-sel4`, nunca por `seL4_Signal`
  desde el servidor.
- Terminación (D-246): al terminar el dueño, el mutex pasa a *owner died* hasta
  su cierre, cada espera recibe 105 exactamente una vez y las peticiones,
  liberaciones y consultas posteriores dan 105. Al terminar el proceso se
  libera su tabla y se descartan, sin responder, sus esperas y sus plazos.
- Una espera se resuelve exactamente una vez: sale de la cola y de los plazos
  antes de recibir su respuesta, y la propiedad se verifica en el host con
  intercalaciones aleatorias de petición, liberación, vencimiento,
  notificación obsoleta y terminación de hilos (`test/os2sem`).
- La imagen `sm` (solo B) ejecuta `SEMMTX.EXE` y `SEMMTXU.EXE`, que se comparan
  con las salidas de ArcaOS 20.45 del 4 de noviembre de 2026
  (`test/s0/semmtx/reglas.txt`), y `SEMTEST.EXE`. Las decisiones de
  implementación están en `docs/specs/SM.md`.

## Terminación de DLL (S13)

- La terminación de un proceso OS/2 pasa por tres fases, con su estado en
  `lib/os2term`, un módulo C neutro que no depende de seL4 ni del ABI de 32
  bits. Fase 1: el proceso queda marcado como «terminando», los hilos se
  detienen sin liberar nada y sus esperas se descartan sin responder. Fase 2:
  el hilo 1, reiniciado en el trampolín de DOSCALLS con su pila reiniciada,
  ejecuta las rutinas de terminación. Fase 3: `proc.terminate` y la liberación
  del estado de la personalidad, incluido `os2sem` (D-150, D-250, D-251).
- Ningún recurso del proceso se libera antes del fin de la fase 2, y cada
  rutina se ejecuta como mucho una vez por proceso y DLL, aunque la terminación
  se inicie por varios caminos. Las pruebas del host lo comprueban contra un
  modelo de referencia (`test/os2term`).
- Protocolo privado: `os2proc.term_next` entrega las rutinas de a una y
  `os2proc.term_done` lleva a la fase 3; lo que no coincide con la copia del
  servidor es un error interno (D-92). La subfase de `DosExitList` está
  prevista antes de `TERMINSTANCE` y no está implementada (D-250, 1).
- El orden es el inverso al de inicialización (D-250, 1). En os2sel4, la
  inicialización sigue el inverso del orden de carga (S6b), distinto del de
  ArcaOS; D-174 registra que no se debe depender de ese orden.
- Los mutex de los hilos detenidos pasan al hilo 1 con su conteo durante la
  terminación, sin *owner died* intermedio (D-250, 5); D-246 sigue rigiendo el
  fin individual de un hilo.
- `time.drop` descarta sin responder la espera de un hilo detenido para
  siempre (D-252); `time.cancel` no cambia.
- Cada rutina ejecutada escribe una línea en COM2 (D-228). La imagen `s13`
  (solo B) cubre las situaciones de D-225 y lo que fijó la revisión de
  `DLLTERM`. Las decisiones de implementación y lo provisional están en
  `docs/specs/S13.md`.

## Ventana de transferencia (S11)

- Cada ranura de hilo tiene una ventana de `2^window_bits` bytes: 16 KB,
  con `window_bits` = 14 en `[limits]` de `idl/servers.toml` (D-221,
  D-253). Memoria la crea con el hilo, atómicamente, y la mapea en la tarea
  y en cada servidor con `window = true` (hoy, la consola). Sus frames
  cuentan como memoria usada del espacio y contra su cuota (precisión de
  D-221).
- Un parámetro `bytes` con `window = true` viaja en el búfer de IPC hasta
  `GEN_MAX_BYTES` (440) y, por encima, por la ventana, en trozos de hasta
  16 KB. El monitor copia entre el invitado y la ventana dentro de tramos de
  época que cierran antes de la IPC (D-207, D-224). Ningún servidor toca
  memoria del invitado (D-220), y el servidor deduce la ventana solo del
  badge (D-222).
- Antes de reutilizar una ranura, y antes de reiniciar el hilo 1 para las
  rutinas de terminación, la personalidad pide `xfer.drain` a cada servidor
  con ventana. El monitor pone la ventana en cero antes de la primera
  entrada del hilo nuevo. Memoria quita las ventanas en `proclife.exit`, al
  final del `exit_order` (D-223, precisión de D-251).
- Con 16 KB, un `DosWrite` de 64 KB tarda 151,5 µs en B, frente a 549,6 µs
  con la fragmentación anterior. Las mediciones, los costos de memoria y
  las decisiones de implementación están en `docs/specs/S11.md`,
  «Resultado».

## Consola de texto: VIO y KBD (hito 6, H6)

![Consola de texto: VIO y KBD](arquitectura/consola-texto.svg)

Etapa 1 cerrada el 16 de noviembre de 2026 (`docs/specs/H6.md`) y etapa 2
cerrada el 23 de noviembre de 2026 (`docs/specs/H6b.md`), en B.

- **Dos APIs, una implementación (D-261, D-262).** La API principal es la de
  32 bits de 32TEXT, en `TEXT32.DLL`, con los ordinales de `os2char2.lib` de
  IBM (D-268). La etapa 1 tiene catorce funciones: `VioGetMode`,
  `VioGetCurPos`, `VioSetCurPos`, `VioWrtTTY`, `VioWrtCharStr`,
  `VioWrtCellStr`, `VioReadCellStr`, `VioScrollUp`, `VioGetAnsi`,
  `VioSetAnsi`, `KbdCharIn`, `KbdPeek`, `KbdFlushBuffer` y `KbdGetStatus`.
  `VIOCALLS` y `KBDCALLS` de 16 bits existen sin exportaciones; en la etapa
  2 serán shims generados que corren en el invitado y llegan al mismo
  despacho del monitor, sin otra petición (D-261, 2; D-271, 4).
- **Fachada (`api/text32.toml`).** `stubgen` arma `VIOMODEINFO`,
  `KBDKEYINFO` y `KBDINFO` con la disposición de `os2powerpc/bsesub.h`
  (D-267), aplica la regla de `cb` de `VioGetMode` observada en ArcaOS y
  escribe solo `fbStatus` cuando no hay tecla. Un handle distinto de 0 da
  436 o 439 sin petición. Los valores propios de OS/2, como 640 × 400, son
  constantes del mapa, no datos del servidor. La referencia sobre `os2char2.dll`
  (D-270) se interpreta con D-272: tres referencias sin primacía automática;
  `h6.exe` da 0 en ArcaOS y en os2sel4, con una lista cerrada de
  diferencias documentadas (`cb` de `VioGetMode`, `Wait` = 5 y
  `KbdGetStatus`, desviaciones de la beta).
- **Servicio `text` (id 18) en `console`.** Una petición por llamada: la
  pantalla completa (4000 bytes) cabe en la ventana de 16 KB, y el build lo
  comprueba; el monitor copia una sola vez (D-220, D-271). `VioWrtTTY` de
  más de 16 KB se trocea como `io.write`. `key_read` es una respuesta
  diferida (D-200), con un banco de `max_tasks × max_threads` fichas, de
  modo que nunca se llena.
- **Un solo dueño de la pantalla (D-263).** `io.write` sobre los handles 0
  a 2 y las llamadas VIO escriben el mismo búfer. `console.write`, el
  camino de diagnóstico de servidores y procesos nativos, va directo a COM1
  y obliga a un redibujo completo después.
- **`lib/textses`** (neutral y puro) reproduce lo observado en ArcaOS con
  la sonda `VIOKBD` (R1): `DosWrite` al handle 1 y `VioWrtTTY` dejan las
  mismas celdas; LF baja sin volver a la columna 0 (D-63); ANSI con la
  lista cerrada de atributo, posición y borrado. Donde la pantalla completa
  y la ventana difieren, sigue la ventana, porque en PPC «full screen
  sessions are in fact just PM Windows with no border» (*A First Look*,
  impresa 102).
- **Dibujo por COM1.** Modo flujo hasta la primera llamada VIO que cambia
  la pantalla o el cursor: los bytes de `io.write` salen como hoy, y las
  imágenes anteriores no cambian. Después, modo pantalla: un redibujo
  completo con prefijo fijo y, por cada petición, una sola ráfaga con las
  celdas que difieren de la sombra del terminal (D-271, 3). Las secuencias
  son ANSI estándar, una decisión de os2sel4 (decisión 8 de H6); fuera de
  0x20 a 0x7E se dibuja `?` hasta decidir la página de códigos.
- **Teclado (D-64, D-266).** Entra por la IRQ 4. Una sola función de
  drenaje (`lib/uart`) sirve a la IRQ y a la espera del transmisor, que
  tiene un límite de 10 ms por byte: vacía el FIFO y cuenta desbordes y
  cola llena (32 teclas), sin pérdidas silenciosas (D-271, 6). El traductor
  convierte las secuencias en eventos con el scan code observado en ArcaOS
  para los 95 caracteres imprimibles (distribución de EE. UU.), Intro,
  retroceso, tabulación, flechas y F1 a F4.
- **Mediciones (D-271, 7).** Un redibujo de una pantalla uniforme son 2190
  bytes; el peor caso, con un atributo distinto por celda, 29 838 bytes,
  unos 2,6 s calculados para un UART real de 115 200 baudios. Sin pérdidas
  de teclado a ritmo humano con redibujos continuos. La transmisión no se
  desacopla en la etapa 1; se revisa en la configuración C, con un UART
  físico.
- **Pruebas.** Las imágenes `h6s` y `h6` usan COM1 como socket, con el
  puente `scripts/h6s_puente.py`, para inyectar teclas. La referencia en
  ArcaOS corre `h6.exe` sobre `os2char2.dll` de IBM (D-270, D-272).
- **N4 del hito 6** (`docs/revisiones/hito6-utilidad.md`): `wdump` carga y
  da la salida y el código de ArcaOS; `exe2bin` y `wtouch` no cargan porque
  su runtime llama a la VIO y KBD de 16 bits con fixups 16:16 y 16:32, y
  pasan a la etapa 2.

- **Etapa 2: shims de 16 bits (H6b, D-273 a D-279).** El cargador admite
  los fixups 13h y 06h observados en programas reales, valida el módulo
  entero antes de aplicar nada y rechaza un objeto `16:16_ALIAS`
  desalineado (D-273, D-277). Cada proceso tiene su LDT tiled, que escribe
  el monitor (D-77) igual que en ArcaOS: un descriptor por tile de lo
  comprometido o cargado, ninguno en lo reservado, límite exacto en los
  objetos de módulo y en el entorno y redondeado en los de `DosAllocMem`,
  selector 0x1528 en la GDT y bit A como diferencia documentada (D-275,
  D-278). Lo publican y retiran los escritores nombrados en A8.2 (gancho de
  `DosAllocMem` y `DosFreeMem`, `thread_start` y la retirada antes de
  `DosExit`), con un cerrojo que cede y escrituras atómicas de 8 bytes; el
  único lector es `ldt_leer` (D-277, D-279). Los shims de `VIOCALLS` y
  `KBDCALLS` son `mov eax`, `vmcall` y `retf n`; el despacho generado del
  monitor lee el marco `_Pascal`, convierte los punteros 16:16 con la LDT y
  llama a las mismas operaciones de `text` (D-274). Solo los VMCALL de un
  mapa de 16 bits leen CS y SS (`gen_id16`), y un marco inválido es la #SS
  que daría la CPU. `DosFlatToSel` y `DosSelToFlat` van por EAX, como en
  ArcaOS (D-276). Pruebas: la sonda `LDTD` y `VIOKBD` en su variante dual
  dan lo mismo que en ArcaOS, y la prueba del ABI (`h6ba`) cumple las
  condiciones A, B y C de D-274; las tres entran en `run-B`. N4: `exe2bin`
  y `wtouch` cargan y terminan con el código de ArcaOS, sin llamar a la VIO
  de 16 bits; `wtouch` no encuentra sus mensajes porque `files` no ve el
  bootfs (criterio aceptado con desviación documentada; pendiente para el
  hito 7). Costo: el monitor creció un 20,7 %, y la ruta de 16 bits cuesta
  unos 1,7 µs más de mediana que la de 32.

## Procesos, handles, pipes y volúmenes (hito 7, H7)

![Procesos, handles, pipes y volúmenes](arquitectura/procesos-archivos-pipes.svg)

Etapa 1 cerrada el 1 de diciembre de 2026 (`docs/specs/H7.md`, R0 a R6), en
B. La etapa 2, H7b (entrega de excepciones, D-105), no empezó (D-284).
Necesidad arquitectónica de los servicios de archivos: `docs/specs/SF.md`.

- **Volúmenes en `files` (SF; D-280 a D-283, D-288).** `files` es un LFS y
  dos PFS en un mismo servidor, sin IPC nueva: `ram` (`C:`, lectura y
  escritura) y `bootfs` (`D:`, el CPIO de D-53 mapeado también en `files`,
  solo lectura). La interfaz LFS ↔ PFS entrega copias a búferes del
  llamador, para que el pager de OS/2 PPC pueda agregarse después. La
  apertura usa conceptos neutros de la IDL y la fachada traduce los bits de
  `DosOpen` (D-281); las reglas de nombres son del volumen: `ram` conserva
  la forma escrita y compara sin distinguir mayúsculas ASCII (D-282). Un
  programa ve su ruta como `D:\<NOMBRE>` y la abre con `DosOpen`.
  Transitorio: el cargador lee el CPIO directo, con los mismos bytes que
  `DosOpen` (D-280, 2).
- **Ejecutables en uso (D-289).** `os2` retiene en `files` el EXE y cada DLL
  de un proceso (lectura, «deny write») después de `proc.create`; la
  retención no es un handle, pertenece al archivo y se libera con
  `proclife.exit`. Reproduce que ArcaOS solo admite abrir un EXE en uso para
  lectura con «deny write» o «deny none».
- **Procesos hijos (D-286, D-290 a D-292).** `DosExecPgm`, `DosWaitChild` y
  `DosKillProcess` están en la personalidad: árbol de procesos,
  `RESULTCODES` y esperas como respuestas diferidas del bucle de `os2`, sin
  hilos nuevos; `proc` sigue neutral. El monitor arma con `pName`, `pArg` y
  los entornos un bloque validado que viaja por la ventana; `os2` lo copia
  antes de cualquier IPC, y su exención de `xfer` y `proclife` se apoya en
  que solo el dueño puede invalidar la ventana (D-292). El EXE se busca en
  el directorio actual y después en el PATH del padre, como observó ArcaOS.
  Medido en B: carga completa de 1,67 ms de mediana; `files.hold` aporta el
  1,3 %.
- **Herencia y estado de los handles (D-287, D-294).** `objects.inherit`
  instala en el hijo referencias válidas con el mismo índice y avisa a cada
  dueño con `objref.add`, todo o nada; los handles 0 a 2 del hijo vienen del
  padre, con su redirección. El estado OS/2 de cada handle es una palabra
  opaca de la personalidad en la entrada de `objects`; `dup` e `inherit`
  aplican máscaras constantes de la fachada, cada bit con su fuente
  observada.
- **Pipes (D-285, D-295, D-296).** Servidor neutral `pipes`, con respuestas
  diferidas y D-223 completa. `objects.create_pair` publica los dos extremos
  o ninguno. Lecturas parciales, escritura que espera el resto, capacidad
  con los 16 bits bajos de `cb` y tope de 65512 (observado), fin de datos
  al cerrar el último escritor y `PEER_CLOSED` (18), traducido a 109, sin
  lectores. La lectura y la escritura van directo del monitor al dueño,
  enrutadas por handle (D-125); `objects` no está en el camino de los datos.
- **Validación.** Sondas duales `ABREEXE`, `HIJOS`, `HERENCIA`, `PIPES` y
  `LANZA` iguales a ArcaOS salvo desviaciones documentadas en cada
  `reglas.txt`; `LANZA` ejercita todo el hito con los programas de N4 como
  hijos, por PATH y con la salida por un pipe. Cada ronda cerró con
  `ci.sh --run` y evidencia versionada (D-293).

## Memoria del invitado

![Espacio lineal del invitado y vistas del host](arquitectura/memoria-invitado.svg)

- El invitado corre con paginación de identidad por hilo, sin PAE: la
  dirección lineal es la física del invitado salvo la página de memoria
  local, que cada hilo ve en su propio frame. La protección es solo de la
  EPT, por páginas de 4 KB (D-11, D-75, D-81, D-205).
- La fachada `lib/os2mem/` pone la arena privada desde `0x10000` hacia
  arriba y la compartida desde `0x1FFF_FFFF` hacia abajo, en reservas de
  64 KB, y reserva al arrancar el bloque de memoria local en `0x1BC0_0000`
  (D-76, D-80, D-131, D-157, D-206).
- La región de sistema tiene la GDT por hilo, el bloque por hilo
  (directorio, tabla y frame de memoria local) y el frame centinela. La GDT y
  el bloque son regiones `internal` de `vmctl`: un puntero de la aplicación
  hacia ellas da `ERROR_INVALID_ADDRESS` (D-205, D-212).
- Memoria crea cada frame y lo mapea en la EPT y en la ventana host de la
  tarea; la personalidad escribe el contenido inicial por la ventana de
  carga, y el monitor, por la ventana host (D-77, D-82, D-83). Los punteros
  se validan con el mapa de páginas de cada proceso (D-86).
- Un frame liberado sale de la EPT con el centinela (D-212) y vuelve al pool
  solo cuando ninguna ranura de época lo alcanza (D-207, D-213). Los
  presupuestos de `[memory_policy]` separan la reserva crítica, la cuota por
  espacio y el resto compartido (D-211).
- `DosQueryMem` se calcula con el registro de la fachada, sin consultar a
  memoria (D-237). `space_destroy` es el `proclife.exit` de memoria (D-198).
  Ver `servers/memory/README.md`.

## Monitor VT-x

![Bucle de salidas del monitor](arquitectura/monitor.svg)

- Cada hilo pide a la personalidad su estado inicial
  (`os2proc.thread_start`: EIP, ESP, TIB, directorio y página de memoria
  local), escribe su GDT y su bloque por hilo por la ventana host una sola
  vez, y entra al invitado con CR0.PG, CR4.PSE y CR3, que relee (D-87,
  D-90, D-204, D-205). La paginación de un hilo no cambia durante su vida.
- `VMCALL` se despacha con la tabla generada; cada acceso al invitado es un
  tramo de época sin IPC (D-23, D-207, D-213). `CPUID` se atiende en el
  monitor. Las excepciones, las violaciones de EPT y los #PF llegan a la
  personalidad con `os2proc.exception`; después de `DosExit` el monitor
  envía `os2proc.exit`. En los dos casos el hilo no vuelve al invitado y
  espera en su notificación (D-89 a D-91, D-210). Un error interno de un
  servicio del núcleo llega con `kind` = 5 (D-92, D-128).
- Las APIs de handles se enrutan con la caché de `lib/objclient/` (D-123).
  Ver `monitor/README.md`.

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

## Generación de código en build (S2)

![Generación de código con stubgen](arquitectura/generacion-stubs.svg)

`stubgen` (Python, solo build) lee la IDL de servicios internos
(`idl/core/`, `idl/os2/`), el mapa de la API OS/2 (`api/`) y
`idl/servers.toml`, todos en TOML (D-30, D-31). Genera los stubs del
invitado, la tabla de despacho del monitor (D-23), los stubs cliente y
demultiplexores con validación de punteros obligatoria (D-32), la tabla de
servidores, los límites, los presupuestos de memoria y los bancos de
respuesta diferida (D-57, D-200, D-209, D-211), y las pruebas en el host.

## Calidad del código (SQ)

SQ agregó al pipeline tres preguntas además de «¿funciona?»: si el código está
bien construido, si respeta la arquitectura y si las pruebas detectarían un
error. No cambia el comportamiento del sistema. Rige el trinquete (D-230): lo
que existía al comenzar SQ es la línea de partida, cada excepción tiene una
justificación, un hallazgo nuevo hace fallar `scripts/ci.sh` y las listas de
excepciones solo disminuyen. Hay tres niveles vigentes y uno diferido.

| Nivel | Qué es | Cuándo corre | ¿Bloquea? |
| --- | --- | --- | --- |
| N1. Construcción y arquitectura | `-Wall -Wextra -Werror` en el código propio (D-231); `gcc -fanalyzer` y `cppcheck` con listas de excepciones (D-231, D-238); las pruebas del host con ASan y UBSan; reglas de arquitectura A1 a A8.2 de `docs/reglas-arquitectura.toml`, comprobadas por `scripts/check_arquitectura.py` (D-232, D-239; escritor de la LDT, D-277) | `scripts/ci.sh`, en cada commit | Sí |
| N2. Métricas, cobertura y mutación | `scripts/metricas.sh` (líneas, binarios, excepciones, estilo de `cppcheck`, cobertura gcov, costos por hilo y por espacio) y `scripts/mutar.sh` (mutador propio con cuatro operadores sobre `servers/memory`, `monitor/paginacion.c`, `lib/os2mem`, `lib/os2sem`, `lib/os2term`, `lib/files` y el cierre de hilos); `out/calidad/` | A mano, al cerrar una spec; no forman parte de `ci.sh` | No. Solo miden; los umbrales se fijan al cerrar SM (D-233, D-240) |
| N3. Revisión independiente | `scripts/revisar.sh` con Codex (D-234, D-241, D-242) | Diferido (D-243): los scripts, el prompt y el esquema quedan en el repositorio sin usarse en `ci.sh`; se retoma en una spec propia | No aplica |
| N4. Utilidad con programas reales | Lugar reservado: `docs/revisiones/<hito>-utilidad.md` | En los hitos; lo define H5 | Criterio del hito |

Lo que `ci.sh` ejecuta de N1 (una línea por comprobador): `fanalyzer`,
`cppcheck`, `sanitizadores` y `arquitectura`; el detalle va a
`out/calidad/`. Lo que mide N2 no tiene umbrales todavía: la primera serie
(cobertura de líneas y ramas, puntuación de mutación, costos) es la línea de
partida para SM. La capa de pruebas de `servers/memory` usa una simulación de
seL4 con modelo de recursos e inyección de errores (`test/memory/sim`, D-240).

## Estado

| Componente | Estado |
| --- | --- |
| Entorno de build, seL4 en Fusion y QEMU, root task de humo con sonda VT-x, `hello.exe` | Implementado (S1) |
| `stubgen`, DOSCALLS de prueba | Implementado (S2, con la enmienda S3) |
| Root task completa, transporte básico y bucle de servidor, probados con servidores de eco | Implementado (S3) |
| Consola sobre COM1; kernel y depuración en COM2 (D-59 a D-66), probada con procesos nativos | Implementado (S7) |
| Parser LX en el host (`lib/lx`, `lxdump`; D-67 a D-74) | Implementado (S6a-1 y S6a-2, EXEPACK:2) |
| Memoria del invitado: servidor de memoria con EPT, ventana host y ventana de carga (D-75 a D-85), probado con una personalidad de prueba | Implementado (S5) |
| Monitor VT-x: estado inicial del vCPU, GDT, bucle de salidas, despacho de `VMCALL` y acceso validado a la memoria del invitado (D-86 a D-95); hito 3 en B | Implementado (S4) |
| Contratos: ejecución OS/2 y servicios internos (D-96 a D-121) | Aprobados; IDL revisada (D-122 a D-134) |
| Servicios núcleo v1: IDL nueva, `objects`, `io`, memoria neutra con backend nativo, caché de rutas (D-122 a D-134) | Implementado (S8) |
| Servidor OS/2: registro global de módulos, trampolín y `os2_exec` (D-147 a D-157); `hello.exe` imprime y termina | Implementado (S6b); hito 4 en B |
| Configuración C (hardware Intel real; D-135 a D-138) | Plan; equipo pendiente. Criterio del hito 5 en C abierto (D-257): la corrida de `h5` en C lo cierra cuando exista el equipo |
| Laboratorio S0: sondas duales en ArcaOS (D-158 a D-164) | En uso: grupos A a G corridos en ArcaOS 5.0.8; comparación dual en las imágenes `s6b` y `s10` |
| Servidor de procesos `proc`, respuesta diferida y servidor OS/2 en bucle único (D-196 a D-202) | Implementado (S9): `create`, `terminate`, `exit`, `wait` diferida, `query` y `cancel`; `proclife` en `objects` y memoria; `boot_task` lanzados por `proc`; `callers` y grafo de `calls` en `stubgen`; procesos OS/2 creados y terminados por `proc`, en serie o en paralelo hasta `os2_max_procs` = 16 |
| Portabilidad: regla estática, `arch/` y build AArch64 (D-143 a D-146, D-180 a D-185) | Implementado (SP): `lib/sel4arch/` y `arch/x86_64/` de la root task, `lib/boot`, `lib/uart` y memoria; regla ampliada (D-183) con la lista de excepciones vacía; `scripts/ci.sh` y `ci.sh --run`. Build AArch64 diferido (D-180) |
| Servicio de tiempo `time`, hora mapeada y `DosSleep` (D-187 a D-192) | Implementado (ST): TSC calibrado con el PIT, plazos por el canal 0 y el IOAPIC, página de hora y `lib/clock`, `wait_until`, `wait_for`, `cancel`, `info` y `proclife`; `DosSleep` declarativo con `monitor.yield`; desde la enmienda E1 (D-215), cuadrícula de tics de 31 ms para `DosSleep` y `QSV_MS_COUNT`; sonda dual `TIEMPO` |
| Nomenclatura `kal42` de la capa entre el kernel y las personalidades (D-214, D-229) | Implementado (SK) |
| Hilos y memoria: paginación por hilo, centinela de la EPT, épocas, presupuestos, memoria local de hilo, `DosQueryMem` y las API de hilos (D-193, D-205 a D-213, D-237) | Implementado (S10, cerrada el 2 de noviembre de 2026): `DosCreateThread`, `DosResumeThread` (limitada), `DosWaitThread`, `DosExit(EXIT_THREAD)` con reutilización de ranuras, `DosAllocThreadLocalMemory` y `DosFreeThreadLocalMemory`; sondas duales `TLM`, `HILOS` y `QUERYMEM` |
| Calidad del código (D-230 a D-236, D-238 a D-243) | Implementado (SQ, cerrada el 3 de noviembre de 2026): N1 en `ci.sh`, N2 con `metricas.sh` y `mutar.sh`, N4 reservado; N3 diferido (D-243) |
| Semáforo mutex y alarma de `time` (SM, D-216 a D-219, D-244, D-246 a D-248) | Implementado (SM): `DosCreateMutexSem`, `DosCloseMutexSem`, `DosQueryMutexSem`, `DosRequestMutexSem` con plazo y `DosReleaseMutexSem`; `time.alarm`; *owner died* y terminación; sonda dual `SEMMTX`; imagen `sm` |
| Terminación de DLL (S13, D-150, D-225, D-228, D-250 a D-252) | Implementado (S13): tres fases en `lib/os2term`, `TERMINSTANCE` en el trampolín de DOSCALLS, `time.drop`, sonda `DLLTERM` (solo ArcaOS, D-160) e imagen `s13` |
| Ventana de transferencia (S11, D-220 a D-224, D-253) | Implementado (S11): ventana de 16 KB por ranura de hilo, `vmctl.window_create`, `xfer` y `proclife` en la consola, `io.write` por la ventana y cliente nativo; imágenes `s11` y `s11n` |
| Archivos (S12, D-254 a D-256) y hito 5 (H5, D-225 a D-228, D-257 a D-259) | H5b cerrada en B (13 de noviembre de 2026): imagen `h5` con tres corridas de `hito5` sin fugas; criterio en C abierto (D-257); N4 en `docs/revisiones/hito5-utilidad.md` (imagen `n4`: los tres programas de terceros fallan en la carga en os2sel4). Corrección de `hito5` por D-259 (`0f00c49`). H5a cerrada (9 de noviembre de 2026, `5b71ad7`): programa, referencia de ArcaOS y mapa de APIs cerrado. S12 implementada: servidor `files` en RAM con el límite `files_space`, núcleo puro `lib/files` (compartir en dos sentidos, reserva del crecimiento por operación, atomicidad por trozo), `objects.open` y `objref.open`, `DosOpen`, `DosRead`, `DosWrite`, `DosSetFilePtr` y `DosClose` sobre archivos, `on_error` en el mapa (precisión de D-128), sonda dual `ARCHIVOS` e imágenes `s12` y `s12n`. |
| Consola de texto (H6 y H6b, D-260 a D-279) | Hito 6 cerrado en B (23 de noviembre de 2026). Etapa 1 (`3466734`): `TEXT32.DLL`, servicio `text` en `console` sobre `lib/textses`, teclado por la IRQ 4, `h6.exe` igual en ArcaOS y os2sel4. Etapa 2 (`8e94740`): fixups 16:16 y 16:32, LDT tiled del proceso, shims de `VIOCALLS` y `KBDCALLS` con conversión en el monitor, `DosFlatToSel` y `DosSelToFlat`; `LDTD`, `VIOKBD` dual y `h6ba` en `run-B`; N4 con el criterio aceptado con desviación documentada (`wtouch`) |
| Procesos, handles, pipes y volúmenes (H7, D-280 a D-296) | Etapa 1 cerrada en B (1 de diciembre de 2026, `7bf435b`): volúmenes `ram` (`C:`) y `bootfs` (`D:`) en `files`; `DosExecPgm`, `DosWaitChild` y `DosKillProcess` con respuestas diferidas en `os2`; herencia y `DosDupHandle` en `objects` con la palabra de la personalidad (D-294); servidor `pipes` con D-223 completa; `ABREEXE`, `HIJOS`, `HERENCIA`, `PIPES` y `LANZA` iguales a ArcaOS salvo desviaciones documentadas; N4 igual byte a byte. Etapa 2 (H7b, excepciones) pendiente |
| Consola interactiva (H8, D-306 a D-317) | Hito cerrado en A y B (8 de diciembre de 2026, `b0d9626`): enrutador y contratos de salida y entrada en `lib/consola`; backend de texto VGA con memoria de dispositivo de la root task (`device_memory`); backend PS/2 i8042 por la IRQ 1 con traductor de set 1 y `textses_tecla_poner`; imágenes `h8v`, `h8t` (en CI) y `h8i` (interactiva, `ECO.EXE` en la pantalla de Fusion sin COM1). En C, sin probar (D-257) |
| Almacenamiento persistente (H9, D-318 a D-325) | Spec aprobada (9 de diciembre de 2026); R0 cerrada; R1 (evidencia de ATA en A y B, ArcaOS y comparación de formatos) en curso |
