# Registro de decisiones

Fuente de verdad del diseño. Una decisión cerrada solo cambia mediante otra
decisión que la modifique explícitamente. Actualizado: 15 de octubre de 2026 (D-46 a D-48, D-50 a D-74; D-49 reservada para la memoria local de hilo).

## Capítulo 0 y 1: base de ejecución

| ID | Decisión | Estado |
| --- | --- | --- |
| D-01 | VIO, KBD y MOU se implementan como API de 32 bits según el modelo OS/2 PPC. Es la única implementación. | Cerrada |
| D-02 | La compatibilidad de 16 bits se limita a shims de thunking sin lógica propia y se entrega después del MVP. | Cerrada |
| D-03 | El gestor de memoria se diseña desde el inicio con región tiled (primeros 512 MB) y soporte de LDT. Bajo D-08, la LDT y la región tiled residen en el espacio lineal del invitado y las administra el monitor. | Cerrada |
| D-04 | Sala limpia: fuentes permitidas son documentación pública de IBM y hallazgos de REA expresados como especificaciones de comportamiento. No se admite código descompilado ni pseudocódigo derivado. Cada spec cita su fuente. | Cerrada (enmendada en Cap. 3) |
| D-05 | Roles: REA observa y responde preguntas de comportamiento; la conversación decide y redacta specs; Claude Code implementa solo desde specs y tests. | Cerrada |
| D-06 | MVP: seL4 x86_64 con VT-x ejecutado en VMware Fusion con VT-x/EPT virtualizado, loader LX y DOSCALLS mínimo ejecutando sin cambios un hello.exe LX de 32 bits compilado con Open Watcom. QEMU se usa para pruebas sin VT-x. | Cerrada (precisada por D-39) |
| D-07 | Lenguaje de los servidores: C. | Cerrada |
| D-08 | El sistema se construye sobre seL4 x86_64 con VT-x. Los programas OS/2 de 32 bits se ejecutan en contenedores de proceso en modo invitado (modo protegido de 32 bits, sin kernel invitado), con un monitor por proceso que traduce las llamadas a IPC de seL4. Los programas nuevos se ejecutan como procesos nativos de 64 bits. | Cerrada |
| D-09 | Marco: seL4 nativo con root task propia sobre libsel4 y sel4runtime. El monitor VT-x es propio y mínimo; las bibliotecas de VMM de seL4 sirven solo como referencia. Se descartan Microkit y CAmkES por su arquitectura estática. | Cerrada |
| D-10 | No se emula la ABI del IBM Microkernel. La frontera de compatibilidad es la API de las DLL; la semántica del microkernel se usa solo como referencia de diseño del IPC interno. | Cerrada |

## Capítulo 2: arquitectura de servidores

| ID | Decisión | Estado |
| --- | --- | --- |
| D-11 | Un proceso OS/2 es una tarea seL4. Cada hilo OS/2 es un TCB con vCPU que alterna entre invitado y monitor con `seL4_VMEnter`. Los hilos comparten la EPT. | Cerrada |
| D-12 | El root task permanece como gestor de tareas neutral, dueño del Untyped, para ambas personalidades. | Cerrada |
| D-13 | El monitor enruta cada VMCALL por servicio. El badge del endpoint identifica PID y TID. | Cerrada |
| D-14 | El loader LX es un componente del servidor OS/2 en el MVP, con interfaz extraíble. | Cerrada |
| D-15 | Los descriptores de GDT y LDT se crean con el bit accessed preestablecido. | Cerrada |
| D-16 | Espacio lineal: 0x0–0xFFFF sin mapear; 0x10000–0x1FFFFFFF región tiled; memoria alta hasta un límite configurable (1 GB por omisión, solo con OBJ_ANY, post-MVP); sobre ese límite, región de sistema con las tablas en el extremo superior. | Cerrada |
| D-17 | GDT por vCPU de 1024 entradas (dos páginas): `0x5B` código y `0x53` datos FLAT con límite 4 GB; `0x150B` TIB con límite `0x30` y base por hilo; `0x63` y `0x6B` reservados; el resto no presente. LDT dispersa, mapeada por páginas. IDT del invitado vacía. | Cerrada |
| D-18 | El monitor mapea los 4 GB del invitado en su espacio host con desplazamiento fijo y lee argumentos sin copias. | Cerrada |
| D-19 | En el MVP el loader precarga todos los objetos LX; la interfaz memoria ↔ loader se diseña como protocolo de pager. | Cerrada |
| D-20 | El servidor OS/2 asigna un bloque por hilo en la arena privada (TIB seguido de TIB2); el monitor fija ahí la base de `0x150B` y usa el TIB solo para cadena de excepciones, límites de pila y Must Complete. | Cerrada (modificada por D-40) |
| D-21 | `0x63` y `0x80` quedan no presentes en el MVP; toda carga de un selector desconocido se registra con selector, EIP, módulo y offset. | Cerrada |
| D-22 | Convención VMCALL: EAX = (id de DLL << 16) \| ordinal, EDX = puntero a argumentos, APIRET en EAX; el monitor avanza EIP en 3. | Cerrada |
| D-23 | Tabla de despacho del monitor generada desde IDL; ordinal desconocido devuelve `ERROR_INVALID_FUNCTION` y se registra. | Cerrada |
| D-24 | Escalares en registros de mensaje; buffers hasta ~900 bytes en el IPC buffer; mayores por ventana de 64 KB por hilo. La IDL marca qué operaciones admiten fragmentación. | Cerrada |
| D-25 | Notificación ligada a cada TCB para eventos asíncronos; un hilo bloqueado en una llamada recibe `ERROR_INTERRUPT`. | Cerrada |
| D-26 | El servidor OS/2 orquesta `DosExecPgm`; con `EXEC_SYNC` la respuesta se difiere hasta que termina el hijo. | Cerrada |
| D-27 | `DosCreateThread` sigue el flujo del hilo 1: TIB y pila en arena privada, nuevo TCB con vCPU que comparte la EPT. | Cerrada |
| D-28 | El invitado arranca en un trampolín de DOSCALLS que ejecuta las inicializaciones de DLL y salta a la entrada del EXE; el mismo trampolín ejecuta la lista de salida. | Cerrada |
| D-29 | Terminación: lista de salida en el invitado, revocación de capabilities con badge, aviso a servidores con estado por PID, liberación de memoria con conteo de referencias, destrucción de la tarea y respuesta al padre. | Cerrada |
| D-30 | Dos fuentes separadas: IDL de servicios internos sin semántica OS/2, y mapa de la API OS/2 que apunta a esos servicios. | Cerrada |
| D-31 | Generador en Python (solo build) con entradas TOML; produce stub del invitado, tabla del monitor, stubs cliente, demultiplexores y pruebas. | Cerrada |
| D-32 | La validación de punteros y tamaños se genera desde el mapa y es obligatoria; ninguna API escribe su marshalling a mano. | Cerrada |
| D-33 | Licencia del proyecto. | **Abierta** |
| D-34 | Política de contribución: sala limpia visible, DCO, sin salida de REA en el repositorio, declaración de asistencia de IA. | **Abierta** (se aplica como propuesta) |

## Capítulo 3: specs del MVP

| ID | Decisión | Estado |
| --- | --- | --- |
| D-04 (enmienda) | Se admite código de terceros (osFree, runtimes de compiladores) como evidencia secundaria de comportamiento: se lee, no se copia, y debe quedar corroborado por documentación IBM, por REA o por un segundo consumidor independiente. | Cerrada |
| D-35 | S6 se divide: S6a (parser LX, probado en el host con `hello.exe` como fixture) y S6b (`DosExecPgm`, trampolín y terminación, D-26 a D-29). | Cerrada |
| D-36 | S7 (consola sobre puerto serie) se adelanta al cuarto lugar: un proceso nativo que imprime en la configuración A valida S2, S3 y el IPC antes de VT-x. | Cerrada |
| D-37 | Entrada del EXE: `[ESP+4]` hmod, `[ESP+8]` 0, `[ESP+0Ch]` entorno, `[ESP+10h]` línea de comandos; EAX–EDI y EBP en 0; el llamador limpia. Si la entrada retorna, el trampolín llama a `DosExit(EXIT_PROCESS, EAX)`. | Cerrada (IBM, especificación LX §2.3) |
| D-38 | El servidor OS/2 construye un bloque contiguo `entorno\0\0` + `ruta\0` + `argv0\0args\0\0`. | Cerrada |
| D-39 | S1 vuelca la tabla de importaciones de `hello.exe`; el mapa mínimo de S2 se define desde ese volcado, no desde D-06. Incluirá al menos `DosQuerySysInfo`. | Cerrada |
| D-40 | Modifica D-20. Bloque por hilo: TIB en +0x00, TIB2 en +0x18, cola en cero hasta +0x30, bloques separados cada 0x40 bytes. FS conserva el límite 0x30; la dirección del bloque es estable durante la vida del hilo. `tib_version` = `tib2_version` = 20. | Cerrada |
| D-41 | El servidor OS/2 es el único escritor de `tib2_ultid`, `tib2_ulpri` (palabra alta en 0) y `tib_ordinal` (único en todo el sistema). DOSCALLS gestiona `usMCCount` localmente (máximo 65535, luego error 650) y solo sale por VMCALL al llegar a 0 con `fMCForceFlag` activo. Los campos del TIB son no confiables. | Cerrada |
| D-42 | DOSCALLS exporta sus constantes absolutas (419 `DosTIB` = 0x150B, 369 `DosFlatCS` = 0x5B, 370 `DosFlatDS` = 0x53, entre otras). El mapa de S2 admite entradas de tipo constante y S6a resuelve importaciones absolutas. | Cerrada |
| D-43 | Cada API del mapa de S2 se clasifica como local (DOSCALLS en el invitado) o remota (VMCALL) según la división de IBM para la personalidad OS/2 de Workplace OS. | Cerrada |
| D-44 | S6a acepta páginas LX sin comprimir, EXEPACK:1 (iterativo) y EXEPACK:2, con fixtures de prueba para los tres formatos. | Cerrada |
| D-45 | `tibprobe.exe` mide también la dirección de un bloque de `DosAllocThreadLocalMemory` respecto del TIB y su comportamiento entre hilos. La ubicación de la memoria local de hilo se decide con ese dato. | Cerrada |
| D-43 (enmienda) | "Local" significa resuelta en cualquier DLL del invitado (DOSCALLS, NLS u otra), sin VMCALL; "remota" significa VMCALL al servidor. | Cerrada |
| D-46 | El MVP incluye NLS.DLL como segunda DLL del invitado (`guest/nls/`). `DosQueryDBCSEnv` es local: con página de códigos 0 (la actual, 437), 437 o 850 escribe solo el terminador `0,0` (sin rangos DBCS) y retorna `NO_ERROR`; con otra página de códigos retorna el error que documenta el *Control Program API*, con el valor confirmado por S0. La correspondencia `NLS.6` = `DosQueryDBCSEnv` requiere fuente en `fuentes.md` (fase 2 del plan de incógnitas). | Cerrada |
| D-47 | El mapa mínimo de S2 son las 11 importaciones de `hello.exe` (`test/fixtures/hello.imports.txt`), todas remotas en el MVP salvo `DosQueryDBCSEnv` (D-46). La clasificación se revisa con D-43 cuando la fase 2 confirme los nombres de los ordinales 224, 254, 256, 257, 291, 299 y 304. | Cerrada |
| D-48 | S6a interpreta el valor de página 05h como EXEPACK:2 (especificación LX §2.5; *OS/2 Technical Update '94*, pp. 971–972). Se confirma o corrige con los fixtures EXEPACK de S0. | Cerrada provisional (pendiente S0) |
| D-50 | Las APIs de handles (`DosWrite`, `DosClose`, `DosResetBuffer`, `DosSetFilePtr`, `DosQueryHType`) son el servicio `handle` del servidor OS/2, dueño de la tabla de handles por proceso. Los handles 0, 1 y 2 quedan enlazados a la consola; el servidor OS/2 reenvía a ella por IPC. | Cerrada |
| D-51 | La acción ante un puntero inválido se declara por API en el mapa (`error` o `exception`). En el MVP todas usan `error` con `ERROR_INVALID_ADDRESS`; el comportamiento real de OS/2 se confirma con S0 y, si difiere, se corrige el mapa, no el generador. | Cerrada |
| D-52 | El código generado del monitor y de los servidores no llama a seL4 directamente: usa una interfaz de transporte (mensaje con palabras y segmentos de bytes) y una interfaz de acceso a la memoria del invitado. El transporte aporta además los búferes de segmento por hilo (`gen_seg_buf`); el código generado no reserva memoria. S4 implementa ambas sobre seL4; las pruebas de S2 usan versiones falsas en el host. | Cerrada |
| D-53 | Arranque: los ELF de los servidores y los archivos del invitado viajan en un CPIO (*newc*) incrustado en la root task con `MakeCPIO`, alineado a página. La root task usa un parser CPIO y un cargador ELF64 propios (sin `util_libs`). Lanza los servidores en el orden de `servers.toml` (memoria, consola, OS/2); cada uno confirma con `task.ready` antes de lanzar el siguiente. La root task mapea el CPIO en solo lectura en el servidor OS/2 como *bootfs* del MVP. | Cerrada |
| D-54 | Untyped: la root task conserva el Untyped de los objetos de control (CNode, VSpace, TCB, vCPU, endpoints, notificaciones, raíz de la EPT, pilas y búferes de IPC). El servidor de memoria recibe al arrancar un *pool* de Untyped (fracción configurable) del que crea los frames del invitado y las tablas intermedias de la EPT. Memoria no pide Untyped a la root task; si el *pool* se agota responde `ERROR_NOT_ENOUGH_MEMORY`. Cuotas y recarga, después del MVP. | Cerrada |
| D-55 | Endpoints y badges: la root task crea un endpoint por servidor y es la única que acuña. Badge de 64 bits: `tipo` (bits 56–63; 1 hilo OS/2, 2 proceso nativo, 3 servidor, 4 fallo), PID (bits 32–55), TID (bits 16–31), bits 0–15 en cero. Badge 0 no se usa. Cada hilo tiene sus propias caps con badge en ranuras fijas del CSpace de su tarea, colocadas al crear el hilo. Un servidor llama a otro con badge de tipo servidor (PID = id del servidor, TID = 0). | Cerrada |
| D-56 | La root task expone el servicio `task` de la IDL (`server = "root"`): `ready`, `create`, `create_thread`, `start_thread`, `quiesce`, `destroy`, `fault_info` y `stats`. Ninguna capability viaja por IPC: la root task escribe directamente las caps que otro servidor necesita en ranuras conocidas (por ejemplo, la EPT y la VSpace de cada proceso en el CSpace de memoria, indexadas por PID). La root task asigna el PID; el servidor OS/2 asigna el TID. | Cerrada |
| D-57 | Descubrimiento de servicios: tabla fija generada por `stubgen` desde `servers.toml` (id, ELF, orden, prioridad, clientes autorizados, recursos). Genera el `enum` de servidores, la disposición del CSpace y la tabla de arranque de la root task. Servicio de nombres, después del MVP. | Cerrada |
| D-58 | Fallos y terminación: el endpoint de fallos de todo TCB es el endpoint de la root task con badge de tipo fallo. La root task registra el fallo, suspende la tarea y avisa a la personalidad dueña por su notificación; la dueña consulta con `task.fault_info` y decide. Las excepciones del invitado son salidas de VM del monitor, no fallos. La caída de un servidor detiene el sistema en el MVP. Para D-29, el servidor OS/2 orquesta: `task.quiesce` (suspender TCB y cancelar envíos con badge), aviso a memoria y consola, `task.destroy` (revocar el Untyped propio de la tarea). | Cerrada |
| D-59 | Alcance de S7: servidor de consola real y procesos de prueba nativos que lo llaman por IPC directo (D-36). El reenvío del servicio `handle` (handles 0 a 2) hacia la consola llega con S6b; S7 fija la interfaz que ese reenvío usará. | Cerrada |
| D-60 | `DosQueryHType` sobre los handles 0 a 2: la consola informa sus propiedades con `console.query` en términos neutros (D-30) y el servidor OS/2 las traduce a los valores OS/2, que requieren fuente IBM (*Control Program API*, pp. 95–96) y confirmación en S0. La traducción y su fuente pertenecen a S6b. | Cerrada |
| D-61 | Puertos serie: COM1 (0x3F8) es exclusivo del servidor de consola. El kernel y la salida de depuración (`seL4_DebugPutChar`) usan COM2 (0x2F8) mediante `console_port=0x2f8 debug_port=0x2f8` en la línea de comandos del kernel. QEMU y Fusion exponen dos puertos serie; las pruebas leen los marcadores en COM2 y la salida de usuario en COM1. | Cerrada |
| D-62 | Servicio `console` (id 6, servidor `console`): `write(buf) → written` con `buf` de hasta `gen_max_bytes()` y sin `fragment`, porque los stubs cliente no fragmentan (S2, decisión 6); quien recibe más bytes los divide antes de llamar. `query() → flags`. La lectura queda reservada (id 3). | Cerrada |
| D-63 | Semántica de `console.write`: bytes sin traducción, cada mensaje se escribe completo sin intercalarse con otro y el envío espera por sondeo de LSR.THRE. Pendiente de S0: confirmar en ArcaOS que la conversión `\n` → `\r\n` la hace el runtime y no el sistema. | Cerrada |
| D-64 | El MVP solo implementa salida por consola. La entrada (IRQ 4) se agrega después con un recurso `irq` en `servers.toml`, cuyo nombre queda reservado. | Cerrada |
| D-65 | El servidor de consola programa el UART al arrancar: 115200 baudios, 8N1, FIFO activada e interrupciones desactivadas. | Cerrada |
| D-66 | Ningún ELF de tarea tiene segmentos `PT_LOAD` que compartan página virtual: se resuelve en el enlace y la comprobación del cargador (S3, decisión 6) no se relaja. La consola no guarda estado por PID en el MVP; modifica D-58: la secuencia de terminación avisa solo a memoria. | Cerrada |
| D-67 | Interfaz del parser LX (S6a): C autónomo (*freestanding*) en `lib/lx/`, compilable en el host y en el servidor OS/2, sin asignar memoria. Se usa por partes: `lx_open` valida y expone tablas; `lx_page` expande una página en un búfer de 4 KB que aporta quien llama; `lx_fixups` aplica los fixups de una página y resuelve importaciones con una función de quien llama (D-19, D-52). | Cerrada |
| D-68 | La entrada del parser es un búfer contiguo en memoria, sin E/S: el *bootfs* en S6b (D-53) y el archivo leído completo en el host. | Cerrada |
| D-69 | Fixups admitidos (LX §2.12): origen 07h (offset de 32 bits) y 08h (relativo de 32 bits), con lista de orígenes; destino interno, importación por ordinal, importación por nombre e interno por tabla de entradas; aditivos. Las constantes absolutas (D-42) llegan por la función de resolución. Se rechazan con error explícito los orígenes de 16 bits y 16:16/16:32 (02h, 03h, 05h, 06h; D-02) y los fixups encadenados. | Cerrada |
| D-70 | El parser aplica cualquier desplazamiento de base. Las DLL del invitado se enlazan con una base propia, distinta de la del EXE, y conservan sus fixups internos (sin el indicador 10h de LX §2.2). La posición de cada DLL en la arena compartida la deciden S6b y memoria. | Cerrada |
| D-71 | Modifica D-35: S6a se divide en S6a-1 (páginas 00h, 01h y 03h; la 02h es error al expandirla y la 04h se rechaza) y S6a-2 (página 05h, EXEPACK:2, con los fixtures de S0; D-48). En S6a-1, EXEPACK:1 se prueba con fixtures sintéticos construidos desde LX §2.17; los fixtures reales de S0 se agregan en S6a-2. | Cerrada |
| D-72 | Validación de la entrada no confiable (LX §2.2): CPU 02h o 03h, OS 01h, orden de bytes y de palabras *little-endian*, nivel de formato 0, tipo de módulo EXE o DLL, tamaño de página 4096 y toda lectura dentro del búfer. El parser devuelve errores internos; S6b los traduce a APIRET con fuente. Pruebas con mutaciones bajo ASan y UBSan. | Cerrada |
| D-73 | El parser expone: objetos y páginas, EIP y ESP, módulos y procedimientos importados, tabla de entradas (32 bits y *forwarders*; su resolución es de S6b) y tablas de nombres residentes y no residentes. | Cerrada |
| D-74 | Verificación de S6a: herramienta de host `lxdump` con salida normalizada, comparada con `wdump` en cada fixture; reubicación comprobada contra la misma DLL enlazada en dos bases. | Cerrada |
| S2 (enmienda) | Enmienda de S2 por S3: `server = "root"`, `servers.toml`, `kind` en `gen_caller` y disposición del CSpace generada. Ver `docs/specs/S2.md`, "Enmienda S3". | Cerrada |
