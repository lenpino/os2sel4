# Monitor VT-x (S4; enmienda S8)

ELF `monitor` que corre en cada tarea OS/2 y en cada uno de sus hilos (Spec
S4 y S8; D-11, D-13, D-18, D-21 a D-23, D-58, D-75, D-86 a D-95, D-123,
D-128). Prepara el vCPU, entra al invitado con `seL4_VMEnter`, despacha cada
`VMCALL` con la tabla generada (enrutando por handle las APIs de `io`) y
convierte las excepciones del invitado y los errores internos en un aviso a
la personalidad (`os2proc.exception`). Solo existe con VT-x (configuración
B).

![Bucle de salidas del monitor](../docs/arquitectura/monitor.svg)

## Módulos

| Archivo | Contenido |
| --- | --- |
| `gdt.c` | Las 1024 entradas de la GDT de D-88. C autónomo, probado en el host (`test/monitor/`). |
| `vmcs.c` | Campos y valores iniciales del VMCS de D-87, con la codificación del SDM de Intel. C autónomo, probado en el host. |
| `salidas.c` | Clasificación de las salidas (D-89) y filtro de `CPUID` (D-91). C autónomo, probado en el host. |
| `cs16.c` | Desde H6b (R5; secciones 5 y 7 de la spec, D-274): detección de un `VMCALL` desde código de 16 bits por el bit D de los derechos de acceso de CS, marco en `SS.base + SP + 4` con su comprobación (SS de 16 bits y utilizable, dirección de retorno y `n` bytes dentro del límite, también con expansión hacia abajo, sin pasar de `0xFFFF`) y formato de las líneas de D-21, D-23 y de las excepciones con `cs=` y `lineal=` cuando CS no es `0x5B`. C autónomo, probado en el host. |
| `paginacion.c` | Directorio y tabla de la paginación del invitado por hilo (Spec S10, R2; D-205): páginas de 4 MB (`CR4.PSE`) con identidad hasta el límite de D-16, salvo la página de memoria local, que se traduce al frame del bloque por hilo; región de la GDT de supervisor y en solo lectura; el resto de la región de sistema, no presente. C autónomo, probado en el host. |
| `marco.c` | Desde H7b (R2): el marco de una excepción entregada. `marco_ubicar` lo ubica bajo SS:SP de la falla solo con las partes ocultas de SS del VMCS: SP o ESP según el bit B, aritmética de 64 bits sin envolver, el marco entero dentro del segmento (también expand-down) y por debajo de 4 GB. `marco_llenar` arma el registro y el contexto con los valores exactos de la falla; `marco_respuesta_valida`, la validación de la respuesta de `os2proc.exception`. C autónomo, probado en el host. |
| `contexto.c` | Desde H7b (R1, decisión de implementación 2; D-297, D-299): carga de un `CONTEXTRECORD` del invitado. Valida todo lo que pide `ContextFlags` antes de aplicar nada: CS, un descriptor de código del anillo 3; SS, de datos escribible del anillo 3; DS, ES, FS y GS, de datos o de código legible del anillo 3, o el selector nulo; RPL 3 y presente en todos. EFLAGS se normaliza y nunca rechaza: toma del contexto CF, PF, AF, ZF, SF, DF, OF, AC e ID, y conserva del vCPU los demás bits. El bit de punto flotante no se carga en R1 [PROV]. C autónomo, probado en el host. |
| `monitor.c`; desde SM (R3), `gen_monitor_sem_deadline` (conversión `monitor.sem_deadline` de `ulTimeout` de `DosRequestMutexSem`: 0 → 0, `0xFFFFFFFF` → `UINT64_MAX`, otro valor → primer instante del reloj no anterior a `ahora + n` ms con `sem_wait_deadline` de `lib/os2tick`, sin redondear al tic; `false`, y error interno de D-92, si el reloj falla o el cálculo desborda; D-247) | Arranque del hilo, bucle de salidas y ganchos del despacho generado; desde ST, `gen_monitor_yield` (`DosSleep(0)`, `seL4_Yield` sin IPC, D-191); desde la enmienda E1, `gen_monitor_tick_deadline` (vencimiento de `DosSleep(n > 0)` en la cuadrícula de tics con `tick_sleep_deadline` de `lib/os2tick` y `clock_now`; `false`, y error interno de D-92, si el reloj falla o el cálculo desborda; D-215) y, con `OS2_MEDIDAS` (imagen `s9p`), el instante del envío de `DosQuerySysInfo` con `lib/clock` («monitor: medida query_sysinfo pid=<n> envio_ns=<t>», registrado después de la llamada); desde H7 R2, también el de `DosExecPgm` («monitor: medida exec_pgm …»), y con `OS2_MEDIDAS_DIFERIDAS` (imagen `h7m`) los envíos se guardan en memoria con su número de secuencia y se escriben justo antes de enviar `DosExit`. Desde S12 (R4), `gen_monitor_file_name` (conversión `monitor.file_name` de `pszFileName` de `DosOpen`: lee la cadena con `os2name_leer` de `lib/os2name` y `gen_guest_read`, página por página, y devuelve el nombre canónico o el motivo; los motivos de `lib/os2name` y los de `gen_dispatch.h` se comprueban iguales en la compilación). Since Spec H10, H10b (D-344, 1), it reads the string as written (`os2name_read_raw`) and asks `os2` to resolve it against the drives of the process (`os2proc.resolve`); the reply gives the reason and the neutral path, and a failure of the call is an internal error. |
| `lib/guestmem/` | `gen_guest_check`, `gen_guest_read` y `gen_guest_write` sobre la ventana host y el mapa de páginas (D-86, D-94); desde S10 (R3), con la página de memoria local de cada hilo traducida a su frame (D-205). |
| `lib/objclient/` | Caché de rutas índice → (dueño, handle) que usa la llamada enrutada generada (D-123). El hilo 1 la inicializa en `main` con `objects.query`. |
| `lib/transport-sel4/` | Transporte de seL4. Desde S11, `gen_client_window` da la ventana de transferencia del hilo que llama (`GEN_WINDOW_TASK(tid)`, D-221). |

## Arranque de un hilo

1. El hilo 1 entra por el punto de entrada del ELF y los demás por
   `kal42_thread_entry` (D-93: la espera de `lib/boot` se registra si pasa
   de 1000 vueltas).
2. `os2proc.thread_start` devuelve EIP, ESP y el bloque TIB (D-78, D-90);
   desde S10 (R2), también `pgdir` (bloque por hilo de D-205) y `tlm`
   (página de memoria local).
3. Desde S11 (R4; D-221, D-223), pone en cero la ventana de transferencia
   de su ranura (`ventana_cero`), antes de la primera entrada al invitado.
   La ranura pudo ser de un hilo anterior, pero la personalidad ya drenó con
   `xfer.drain` a todos los servidores con ventana, así que nadie más la
   usa. Después escribe su GDT en `0xF000_0000 + tid × 0x2000` por la ventana host; la
   región la reserva la personalidad con `vmctl` (D-131), en la EPT es de
   solo lectura (D-76) y los descriptores llevan el bit accessed (D-15).
4. Escribe el directorio (`pgdir`) y la tabla (`pgdir + 0x1000`) por la
   ventana host con `paginacion_llenar`, antes de la primera entrada, y no
   los vuelve a cambiar (invariante de D-205). Un bloque inválido (también
   `pgdir` = 0, desde S10, R3) registra «monitor: bloque por hilo inválido
   pgdir=… tlm=…» e informa un error interno (`kind` 5): el hilo no entra
   al invitado. Después fija la traducción de `lib/guestmem` del hilo
   (`guestmem_hilo(tlm, pgdir + 0x2000)`) y, desde S10 (R5b), su ranura de
   épocas con su tid (`guestmem_ranura`). Un tid ≥ 512 no tiene ranura: el
   monitor informa un error interno (`kind` 5). Desde S10 (R9), la ranura
   de un TCB que se reutiliza debe estar en 0 al arrancar; si no, también
   es un error interno. Después de enviar `DosExit` (`os2proc.exit`, sin
   respuesta), el hilo no vuelve al invitado: comprueba que su ranura esté
   en 0 (si no, error interno) y espera en su notificación hasta que la
   personalidad lo detiene o termina el proceso (D-90, D-208 y D-210). Con `OS2_PRUEBA_EPOCA`
   (imagen `s10p`), un hilo cuyo EIP es un valor de sonda intenta escribir
   `G` o su dirección en la ventana host, y registra antes la dirección y la
   `ip` de la instrucción de almacenamiento («monitor: prueba de épocas …»).
5. Escribe el VMCS con la cap de su vCPU en `GEN_SLOT_VCPU(tid)` (D-95) y
   pone EAX a EDI y EBP en 0 con `WriteRegisters` (D-87). `CR3` = `pgdir`, `CR0.PG` = 1 y `CR4.PSE` = 1; relee `CR3` (D-204),
   y, si `CR3` releído no es `pgdir`, informa un error interno. Solo con
   `OS2_PAGINACION` (imagen `s10p`) registra además «monitor: paginación
   tid=… cr0=… cr3=… cr4=…»; las demás imágenes no escriben esa línea.

## Bucle de salidas (D-89)

| Salida | Acción |
| --- | --- |
| `VMCALL` (18), largo 3 | `gen_dispatch({1, pid, tid}, EAX, EDX)`; si `gen_dispatch_known(EAX)` es falso registra `monitor: VMCALL desconocido eax=… eip=…`, seguido de `<DLL>.<ordinal>` si el id de DLL está en el mapa (entradas provisionales, Spec H6, R2); EAX = resultado y EIP + 3. Desde H6b (R5 y R6), para una entrada de un mapa de 16 bits (`gen_id16(EAX)`, una máscara generada, D-279) llamada con CS de 16 bits (bit D en 0), el despacho recibe la dirección lineal del marco (`SS.base + SP + 4`) en lugar de EDX y EAX es el APIRET con los 16 bits altos en 0; los demás registros, indicadores y selectores no cambian (D-274, C). Un marco inválido es la `#SS` que habría dado la CPU: `monitor: excepción tipo=1 vector=0xc …` y `exception(kind = 1, vector = 12, error = 0)`; también lo es un identificador de 16 bits llamado con CS de 32 bits. El camino de 32 bits no lee ningún campo del VMCS (D-271). El marco cubre la dirección de retorno y los `n` bytes de argumentos de la entrada (`gen_frame16`). Cada puntero 16:16 se convierte con `gen_monitor_ptr16`, que lee el descriptor con `ldt_leer` (sin cerrojo, carga atómica de 8 bytes; D-279, 1) y calcula la dirección lineal y los bytes hasta el fin del segmento con `ldt_alcance` |
| `CPUID` (10) | `CPUID` del host con EAX y ECX del invitado, sin los bits de hipervisor ni VMX (D-91); EIP + largo |
| Excepción (0) | `#GP` con código distinto de 0: `monitor: selector … eip=…` (D-21); `exception(kind = 1)`; en un `#PF` (desde S10, R2), `addr` = dirección lineal (la cualificación). Desde H7b, R3, en INT3 e INTO el EIP informado es el de la instrucción siguiente, como en un trap [OBS `INT3`; INTO, INF] |
| CS distinto de `0x5B` en un evento anormal (desde H6b, R5) | Las líneas de D-21, D-23 y `monitor: excepción de puntero` agregan `cs=<selector> lineal=<base de CS + EIP>`. Las demás salidas que terminan en `exception` registran `monitor: excepción tipo=<k> vector=<x> error=<x> eip=<x> cs=<x> lineal=<x>`. `exception` recibe la dirección lineal como `eip`, de modo que la personalidad encuentra el módulo y el offset. Con el código plano, las líneas y los argumentos no cambian |
| Violación de EPT (48) | `exception(kind = 2)`, `addr` = dirección física, `error` = cualificación |
| Triple falta (2) | `exception(kind = 3)` |
| EPT errónea (49) y otras | `exception(kind = 4)` con la razón en `vector` (también una `VMCALL` de otro largo) |
| VM entry fallida (33 o `0xFFFFFFFF`) | Registra `VMX_DATA_INSTRUCTION_ERROR` y el VMCS escrito y leído; `exception(kind = 4)` |
| Interrupción externa (1) y notificación | Reentrar sin cambios |
| Error de `WriteVMCS`, `ReadVMCS` o `WriteRegisters` | `monitor: error de seL4 …` y `exception(kind = 5)` |
| `INTERNAL`, estado o APIRET no declarado o respuesta mal formada durante una `VMCALL` (D-128) | `gen_internal_error`: `monitor: error interno dll=… ordinal=… estado=…` y `exception(kind = 5)` con el estado en `vector` y `(dll << 16) \| ordinal` en `error` |

Después de `exception` el hilo espera para siempre en su notificación y no
vuelve al invitado; la personalidad termina el proceso (D-29, D-58).

**`monitor.context` (Spec H7b, R1, decisión de implementación 2).** El
ordinal privado `DOS_XCPT_CONTEXT` (`0xFFF8` de DOSCALLS) lo atiende el
propio monitor, sin IPC (`gen_monitor_context`). El monitor lee el
`CONTEXTRECORD` completo con `gen_guest_read`, lee el estado actual del vCPU,
construye el nuevo con `contexto.c` y solo entonces escribe el VMCS, los
registros y el EIP. Si lo carga, `vmcall()` no escribe EAX ni avanza el EIP.
Si lo rechaza, porque el registro es ilegible o un selector es inválido,
registra `monitor: contexto rechazado motivo=<ilegible|selector> …`, no cambia
el vCPU y devuelve 87; DOSCALLS termina el proceso con `os2proc.xcpt_end`
[PROV, D-299]. `DOS_XCPT_END` (`0xFFF7`, `os2proc.xcpt_end`) no tiene
respuesta: como tras `DosExit`, el hilo no vuelve al invitado.

**Entrega de una falla (Spec H7b, R2; D-297).** Una excepción de `kind` 1 o 2
(también un puntero inválido de una API y el `#SS` de un marco de 16 bits) se
informa con `os2proc.exception`, que ahora responde la acción. El informe
lleva en `datos` los cuatro primeros bytes en el EIP lineal, el acceso del
puntero de la API y `tib_pexchain` del hilo. Con `ACTION_DELIVER`, el monitor
escribe el marco con `gen_guest_write` y entra a `DOS_XCPT_ENTRY` con ESP =
el marco, DF sin cambios y TF en 0. Una falla en código que no es el plano
corre el manejador con CS, SS, DS y ES planos y FS = el TIB del hilo, y el
contexto conserva los valores de la falla. Si el marco no se puede escribir,
registra `monitor: marco invalido motivo=…`, informa una vez `kind` 7 y el
hilo no vuelve [PROV, D-299]. Un error de seL4 del informe se registra sin
segundo informe; una respuesta mal formada se informa una vez como `kind` 5.

## Enrutamiento por handle (D-123, enmienda S8)

Las APIs de handles (`DosWrite`, `DosSetFilePtr`, `DosQueryHType`,
`DosResetBuffer`) van a `io` del dueño que da la caché; `DosClose` va a
`objects.close`, con el handle completo de la caché. El reintento único ante
`INVALID_HANDLE` lo hace `gen_call_route` (generado).

## Ventana de transferencia (Spec S11; D-220 a D-224, D-253)

- Los parámetros `bytes` con `window = true` de la IDL (hoy, `buf` de
  `io.write`) viajan en el búfer de IPC hasta `GEN_MAX_BYTES` (440). Por
  encima, viajan por la ventana de 16 KB del hilo (`window_bits` = 14),
  en trozos de hasta `GEN_WINDOW_BYTES`. Un último trozo de 440 bytes o
  menos va en el mensaje (D-224, 1). La longitud de un trozo por ventana va
  en la última palabra de la petición.
- La copia entre el invitado y la ventana la hace el código generado con
  `gen_guest_read` y `gen_guest_write`, dentro de tramos de época que
  cierran antes de cada IPC (regla A8; D-207). El monitor nunca mapea
  memoria del invitado en un servidor (D-77, D-220).
- Una salida por ventana copia al invitado exactamente los n bytes que
  devolvió el servidor, y solo con `OK`. Un n mayor que lo pedido es
  `INTERNAL` (D-92), y un n menor termina el recorrido (D-224, 2). Si falla
  un trozo posterior al primero, rige D-128: se informa el error y no se
  escriben salidas (provisional, D-224, 3).

## Transporte (D-92, D-94)

El monitor usa `lib/transport-sel4/` sin cambios, sin plazo de espera. Un
error de transporte (una cap de endpoint inválida) no vuelve como código: es
un fallo de cap que llega a la root task por la ruta de D-58. Los argumentos
se leen por la ventana host solo después de validarlos con el mapa de
páginas; no hay copia entre tareas.

## Pruebas

- `test/monitor/` y `test/guestmem/` (en `scripts/test-host.sh`): GDT,
  VMCS, clasificación de salidas y acceso validado, con ASan, UBSan y
  autonomía.
- Imagen S4 (`scripts/build.sh B s4`, `scripts/test-s4.sh B`): ver
  `test/s4/`. Los casos 1 a 17 (S4 y S8), tres veces, en unos 6 s en Fusion;
  el 17 provoca un error interno y comprueba que el hilo no vuelve al
  invitado.
- Imagen S10P (`scripts/build.sh B s10p`, `scripts/test-s10p.sh B`): CR3 y
  paginación por hilo (S10, R2); ver `test/s10p/`.
- Imagen S11 (`scripts/build.sh B s11`, `scripts/test-s11.sh B`): escrituras
  por la ventana, vida útil de la ranura y terminación con una escritura en
  curso; ver `test/s11/`.
