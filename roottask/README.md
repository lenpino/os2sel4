# Root task

Gestor de tareas neutral y dueño del Untyped (D-09, D-12). La imagen de S1
(`scripts/build.sh A|B`) solo imprime la línea de humo y, en B, corre la
sonda VT-x. La imagen S3 (`scripts/build.sh A|B s3`) además arranca los
servidores y atiende el servicio `task` (Spec S3). La imagen S7 arranca igual,
con la consola real en el CPIO (Spec S7).

## Módulos

| Archivo | Contenido | Decisiones |
| --- | --- | --- |
| `main.c` | Línea de humo, sonda de `arch/` y arranque ordenado: pool, endpoints y notificaciones, servidores en `boot_order` con su `task.ready`, puertos E/S (uno o varios rangos, `GEN_SLOT_IOPORT_RANGE`, Spec ST), IRQ del IOAPIC con la notificación del servidor y el bit `KAL42_NOTIFY_IRQ` (`GEN_SLOT_IRQ`, Spec ST) y *bootfs*. Desde S9 crea solo servidores: acuña en el CNode de `proc` la notificación de cada otro servidor (`GEN_SLOT_NOTIFY_OWNER`, bit `KAL42_NOTIFY_PROC`) y, al terminar, señala a `proc` (`KAL42_NOTIFY_BOOT`), que lanza los `boot_task`. Desde SM (R1) acuña en el CNode de `time` la notificación de cada servidor con `alarm_client` (`GEN_SLOT_NOTIFY_ALARM`, bit `KAL42_NOTIFY_ALARM`) | D-12, D-53, D-54, D-57, D-197, D-218 |
| `alloc.c/.h` | Untyped de la root task con marca de agua por cap, selección del pool (de mayor a menor sin superar el objetivo), Untyped propio por tarea reutilizable y ranuras del CSpace | D-54 |
| `tareas.c/.h` | Tabla de tareas e hilos: CNode, VSpace, página de arranque (versión 3, con `counter_mhz`), página de hora (Spec ST: un frame del Untyped de la root task creado en `tareas_init`, mapeado en `KAL42_CLOCK_PAGE` con escritura en el servidor con `clock_writer` y en solo lectura en toda otra tarea), carga de segmentos (con `lib/sel4arch`), espacio del invitado y vCPU por `arch.h` cuando `arch_guest_supported()`, endpoints con badge, notificación ligada, `quiesce` y `destroy`. Desde S10 (R9; D-208), `stop_thread` (`hilo_detener`): suspende el TCB, cancela los envíos con sus badges y vacía su notificación, que desliga para sondearla y vuelve a ligar (recibir en una notificación ligada a otro TCB es un *cap fault* en seL4 16.0.0). `create_thread` sobre una ranura detenida la reutiliza (`hilo_reutilizar`): el mismo TCB, vCPU, caps, pilas y búfer de IPC, con el búfer en cero, los registros reescritos y la prioridad nueva. Desde S13 (R1; D-251, 1 y 2), `stop_thread` acepta el hilo 1 y `create_thread` reutiliza su ranura detenida por `kal42_thread_entry` (no por `_start`, para no repetir la inicialización de la tarea), con la pila del monitor debajo de la página inicial de sel4runtime, que no se reutiliza. Exporta `tarea_obj`, `tarea_guardar` y `tarea_soltar` para `arch/` | D-11, D-25, D-55, D-56, D-58, D-182 |
| `servicio.c/.h` | Operaciones del servicio `task` (las llama el demultiplexor generado, que comprueba `callers` desde S9), dueño de cada proceso, cola de fallos por dueño con aviso a su notificación, y bucle de recepción | D-56, D-58, D-29, D-197, D-201 |
| `cpio.c/.h` | Parser CPIO *newc*; sin seL4, probado en el host | D-53 |
| `elf.c/.h` | Validación de ELF64 para la máquina que se le pasa (`sel4arch_elf_machine()`), segmentos, permisos, frames y símbolos; sin seL4, probado en el host | D-53 |
| `arch.h` | Interfaz de arquitectura: `arch_guest_supported()`, `arch_guest_space_create`, `arch_guest_thread_bind`, `arch_ioports_grant`, `arch_irq_grant` (Spec ST; devuelven `seL4_Error`, precisión de D-182), `arch_counter_mhz` (Spec ST) y `arch_probe` | D-181, D-182, D-189 |
| `arch/x86_64/arch.c` | Raíz EPT PML4 y vCPU con su enlace al TCB (solo con VT-x), `IOPortControl`, `seL4_IRQControl_GetIOAPIC` (flanco y nivel alto), frecuencia del TSC del *bootinfo* extra (`SEL4_BOOTINFO_HEADER_X86_TSC_FREQ`) y sonda | D-95, D-143, D-189 |
| `arch/x86_64/soporte.c` | `arch_guest_supported()`: 1 con VT-x (B), 0 sin él (A); aparte para que lo enlace `s3test` | D-182 |
| `arch/x86_64/vtx_probe.c/.h` | Sonda VT-x de S1 (B); revoca su untyped al terminar | — |

Código generado que se compila aquí: `out/gen*/roottask/gen_boot_table.c` (tabla
de arranque, E5) y `out/gen*/servers/root/gen_task_demux.c` (servicio `task`).

## Detalles de implementación

- Todo objeto de una tarea sale de su Untyped propio: destruirla es revocarlo.
  CNode, VSpace, EPT y TCB quedan en ranuras de la root task; los frames y
  tablas ya mapeados y el vCPU van a un CNode auxiliar de la tarea (2^11
  ranuras) que solo ve la root task.
- La root task escribe en los frames nuevos a través de una ventana propia en
  `0x0000_0080_0000_0000`.
- `task.stats` cuenta como libres los bytes no asignados del Untyped de la
  root task; los Untyped de tarea guardados para reutilizar cuentan como
  usados. `tasks` cuenta los procesos vivos.
- El servidor de memoria es el que tiene `untyped_pool_percent`; la
  personalidad, el que tiene `personality`. La root task no conoce nombres.
- Dueño de un proceso (Spec S9, D-197): el servidor que `proc` indica en
  `task.create` (`owner`). Solo el dueño o `proc` pueden operar sobre el
  proceso; un fallo se encola con su dueño, se avisa en la notificación del
  dueño y `task.fault_info` devuelve solo los fallos del llamador.
- **Memoria de dispositivo** (Spec H8, R3): un servidor con `device_memory =
  [[primero, último]]` en `servers.toml` (un solo rango, alineado a 4 KB;
  lo valida `stubgen`) recibe esos frames mapeados sin caché y con escritura
  en `KAL42_DEVMEM_BASE` (`0x8000_0000`) de su VSpace, en orden. La root task
  busca el Untyped de dispositivo del *bootinfo* que cubre el rango, avanza
  su marca de agua con Untyped hijos de la mayor potencia de dos alineada que
  cabe (para 0xB8000 desde 0x0: 512, 128, 64 y 32 KB) y retipa los frames.
  Los frames quedan en el CNode auxiliar de la tarea; el servidor no retipa
  nada (D-314 es solo para la sonda de R1). Un rango ya retipado o sin
  Untyped que lo cubra detiene el arranque. Escribe en COM2 «S3 memoria de
  dispositivo <servidor> <dirección> bytes=<n>». El mapeo sin caché es
  `sel4arch_page_map_device` (`lib/sel4arch`).
- Un fallo con `tid` = 0 es de un servidor (solo ellos usan tid 0): se imprime
  `S3 FALLO SERVIDOR <nombre>` y se llama a `seL4_DebugHalt`.
