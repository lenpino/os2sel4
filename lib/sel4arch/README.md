# lib/sel4arch

Primitivas de VSpace de seL4 (Spec SP, R2; D-181, D-182) que usan la root
task y el servidor de memoria: tipos de objeto de un frame y de la raíz de un
VSpace, asignación al ASID pool, mapeo y desmapeo de frames y tablas, tipo de
la tabla que falta tras un `seL4_FailedLookup`, máquina ELF y registros
iniciales de un hilo.

| Archivo | Contenido |
| --- | --- |
| `sel4arch.h` | Interfaz neutra. Todas las funciones devuelven el `seL4_Error` de la invocación que envuelven, salvo `sel4arch_frame_type`, `sel4arch_vspace_type` (tipo de objeto) y `sel4arch_elf_machine` (`e_machine`). |
| `arch/x86_64/sel4arch_arch.h` | Tamaño del contexto de registros (`SEL4ARCH_CONTEXT_WORDS`, 20 palabras). |
| `arch/x86_64/sel4arch.c` | Paginación de cuatro niveles (PML4, PDPT, PD y PT) con los atributos por omisión, ASID, `EM_X86_64` (62) y registros `rip`, `rsp` y `rdi`. |

CMake elige `arch/${KernelSel4Arch}/` con `os2sel4_arch_dir`; si no existe
para la arquitectura configurada, la configuración falla.

## Detalles

- `sel4arch_table_for_lookup(&type)` lee el nivel de la búsqueda fallida del
  buffer de IPC: se llama inmediatamente después de que `sel4arch_page_map`
  devuelva `seL4_FailedLookup`, sin otra invocación de seL4 entre ambas
  (decisión de implementación de SP). El algoritmo de reintento (crear la
  tabla que falta y volver a mapear) está en el código neutro de cada
  componente.
- `struct sel4arch_context` es opaca para el código neutro y mide lo mismo
  que el contexto de registros de seL4 (lo comprueba un `_Static_assert` en
  `arch/`). `sel4arch_thread_regs` la pone en cero y fija IP, SP y el primer
  argumento; `sel4arch_thread_write` la escribe en el TCB sin reanudarlo.
- Sin pruebas en el host: envuelve llamadas al kernel. La cubren las pruebas
  de integración (`scripts/ci.sh --run`).

`sel4arch_page_map_device` (Spec H8, R3) mapea un frame de memoria de
dispositivo con el atributo de caché que necesita: en x86_64,
`seL4_X86_CacheDisabled`, el que usó la sonda de R1 para releer lo que
escribió en 0xB8000.
