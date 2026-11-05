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
| `paginacion.c` | Directorio y tabla de la paginación del invitado por hilo (Spec S10, R2; D-205): páginas de 4 MB (`CR4.PSE`) con identidad hasta el límite de D-16, salvo la página de memoria local, que se traduce al frame del bloque por hilo; región de la GDT de supervisor y en solo lectura; el resto de la región de sistema, no presente. C autónomo, probado en el host. |
| `monitor.c`; desde SM (R3), `gen_monitor_sem_deadline` (conversión `monitor.sem_deadline` de `ulTimeout` de `DosRequestMutexSem`: 0 → 0, `0xFFFFFFFF` → `UINT64_MAX`, otro valor → primer instante del reloj no anterior a `ahora + n` ms con `sem_wait_deadline` de `lib/os2tick`, sin redondear al tic; `false`, y error interno de D-92, si el reloj falla o el cálculo desborda; D-247) | Arranque del hilo, bucle de salidas y ganchos del despacho generado; desde ST, `gen_monitor_yield` (`DosSleep(0)`, `seL4_Yield` sin IPC, D-191); desde la enmienda E1, `gen_monitor_tick_deadline` (vencimiento de `DosSleep(n > 0)` en la cuadrícula de tics con `tick_sleep_deadline` de `lib/os2tick` y `clock_now`; `false`, y error interno de D-92, si el reloj falla o el cálculo desborda; D-215) y, con `OS2_MEDIDAS` (imagen `s9p`), el instante del envío de `DosQuerySysInfo` con `lib/clock` («monitor: medida query_sysinfo pid=<n> envio_ns=<t>», registrado después de la llamada). |
| `lib/guestmem/` | `gen_guest_check`, `gen_guest_read` y `gen_guest_write` sobre la ventana host y el mapa de páginas (D-86, D-94); desde S10 (R3), con la página de memoria local de cada hilo traducida a su frame (D-205). |
| `lib/objclient/` | Caché de rutas índice → (dueño, handle) que usa la llamada enrutada generada (D-123). El hilo 1 la inicializa en `main` con `objects.query`. |

## Arranque de un hilo

1. El hilo 1 entra por el punto de entrada del ELF y los demás por
   `kal42_thread_entry` (D-93: la espera de `lib/boot` se registra si pasa
   de 1000 vueltas).
2. `os2proc.thread_start` devuelve EIP, ESP y el bloque TIB (D-78, D-90);
   desde S10 (R2), también `pgdir` (bloque por hilo de D-205) y `tlm`
   (página de memoria local).
3. Escribe su GDT en `0xF000_0000 + tid × 0x2000` por la ventana host; la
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
| `VMCALL` (18), largo 3 | `gen_dispatch({1, pid, tid}, EAX, EDX)`; si `gen_dispatch_known(EAX)` es falso registra `monitor: VMCALL desconocido eax=… eip=…`; EAX = resultado y EIP + 3 |
| `CPUID` (10) | `CPUID` del host con EAX y ECX del invitado, sin los bits de hipervisor ni VMX (D-91); EIP + largo |
| Excepción (0) | `#GP` con código distinto de 0: `monitor: selector … eip=…` (D-21); `exception(kind = 1)`; en un `#PF` (desde S10, R2), `addr` = dirección lineal (la cualificación) |
| Violación de EPT (48) | `exception(kind = 2)`, `addr` = dirección física, `error` = cualificación |
| Triple falta (2) | `exception(kind = 3)` |
| EPT errónea (49) y otras | `exception(kind = 4)` con la razón en `vector` (también una `VMCALL` de otro largo) |
| VM entry fallida (33 o `0xFFFFFFFF`) | Registra `VMX_DATA_INSTRUCTION_ERROR` y el VMCS escrito y leído; `exception(kind = 4)` |
| Interrupción externa (1) y notificación | Reentrar sin cambios |
| Error de `WriteVMCS`, `ReadVMCS` o `WriteRegisters` | `monitor: error de seL4 …` y `exception(kind = 5)` |
| `INTERNAL`, estado o APIRET no declarado o respuesta mal formada durante una `VMCALL` (D-128) | `gen_internal_error`: `monitor: error interno dll=… ordinal=… estado=…` y `exception(kind = 5)` con el estado en `vector` y `(dll << 16) \| ordinal` en `error` |

Después de `exception` el hilo espera para siempre en su notificación y no
vuelve al invitado; la personalidad termina el proceso (D-29, D-58).

## Enrutamiento por handle (D-123, enmienda S8)

Las APIs de handles (`DosWrite`, `DosSetFilePtr`, `DosQueryHType`,
`DosResetBuffer`) van a `io` del dueño que da la caché; `DosClose` va a
`objects.close`, con el handle completo de la caché. El reintento único ante
`INVALID_HANDLE` lo hace `gen_call_route` (generado).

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
