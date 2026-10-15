# Monitor VT-x (S4)

ELF `monitor` que corre en cada tarea OS/2 y en cada uno de sus hilos (Spec
S4; D-11, D-13, D-18, D-21 a D-23, D-58, D-75, D-86 a D-95). Prepara el
vCPU, entra al invitado con `seL4_VMEnter`, despacha cada `VMCALL` con la
tabla generada y convierte las excepciones del invitado en un aviso a la
personalidad. Solo existe con VT-x (configuración B).

![Bucle de salidas del monitor](../docs/arquitectura/monitor-s4.svg)

## Módulos

| Archivo | Contenido |
| --- | --- |
| `gdt.c` | Las 1024 entradas de la GDT de D-88. C autónomo, probado en el host (`test/monitor/`). |
| `vmcs.c` | Campos y valores iniciales del VMCS de D-87, con la codificación del SDM de Intel. C autónomo, probado en el host. |
| `salidas.c` | Clasificación de las salidas (D-89) y filtro de `CPUID` (D-91). C autónomo, probado en el host. |
| `monitor.c` | Arranque del hilo, bucle de salidas y ganchos del despacho generado. |
| `lib/guestmem/` | `gen_guest_check`, `gen_guest_read` y `gen_guest_write` sobre la ventana host y el mapa de páginas (D-86, D-94). |

## Arranque de un hilo

1. El hilo 1 entra por el punto de entrada del ELF y los demás por
   `os2sel4_thread_entry` (D-93: la espera de `lib/boot` se registra si pasa
   de 1000 vueltas).
2. `process.thread_start` devuelve EIP, ESP y el bloque TIB (D-78, D-90).
3. Escribe su GDT en `0xF000_0000 + tid × 0x2000` por la ventana host; en la
   EPT es de solo lectura (D-76) y los descriptores llevan el bit accessed
   (D-15).
4. Escribe el VMCS con la cap de su vCPU en `GEN_SLOT_VCPU(tid)` (D-95) y
   pone EAX a EDI y EBP en 0 con `WriteRegisters` (D-87).

## Bucle de salidas (D-89)

| Salida | Acción |
| --- | --- |
| `VMCALL` (18), largo 3 | `gen_dispatch({1, pid, tid}, EAX, EDX)`; si `gen_dispatch_known(EAX)` es falso registra `monitor: VMCALL desconocido eax=… eip=…`; EAX = resultado y EIP + 3 |
| `CPUID` (10) | `CPUID` del host con EAX y ECX del invitado, sin los bits de hipervisor ni VMX (D-91); EIP + largo |
| Excepción (0) | `#GP` con código distinto de 0: `monitor: selector … eip=…` (D-21); `exception(kind = 1)` |
| Violación de EPT (48) | `exception(kind = 2)`, `addr` = dirección física, `error` = cualificación |
| Triple falta (2) | `exception(kind = 3)` |
| EPT errónea (49) y otras | `exception(kind = 4)` con la razón en `vector` (también una `VMCALL` de otro largo) |
| VM entry fallida (33 o `0xFFFFFFFF`) | Registra `VMX_DATA_INSTRUCTION_ERROR` y el VMCS escrito y leído; `exception(kind = 4)` |
| Interrupción externa (1) y notificación | Reentrar sin cambios |
| Error de `WriteVMCS`, `ReadVMCS` o `WriteRegisters` | `monitor: error de seL4 …` y `exception(kind = 5)` |

Después de `exception` el hilo espera para siempre en su notificación y no
vuelve al invitado; la personalidad termina el proceso (D-29, D-58).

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
  `test/s4/`. Los nueve casos de la spec, tres veces, en unos 5 s en Fusion.
