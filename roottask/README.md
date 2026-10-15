# Root task

Gestor de tareas neutral y dueño del Untyped (D-09, D-12). La imagen de S1
(`scripts/build.sh A|B`) solo imprime la línea de humo y, en B, corre la
sonda VT-x. La imagen S3 (`scripts/build.sh A|B s3`) además arranca los
servidores y atiende el servicio `task` (Spec S3). La imagen S7 arranca igual,
con la consola real en el CPIO (Spec S7).

## Módulos

| Archivo | Contenido | Decisiones |
| --- | --- | --- |
| `main.c` | Línea de humo, sonda VT-x y arranque ordenado: pool, endpoints y notificaciones, servidores en `boot_order` con su `task.ready`, puertos E/S, *bootfs* y procesos de arranque | D-12, D-53, D-54, D-57 |
| `alloc.c/.h` | Untyped de la root task con marca de agua por cap, selección del pool (de mayor a menor sin superar el objetivo), Untyped propio por tarea reutilizable y ranuras del CSpace | D-54 |
| `tareas.c/.h` | Tabla de tareas e hilos: CNode, VSpace, página de arranque, carga de segmentos, raíz de la EPT y vCPU (B), endpoints con badge, notificación ligada, `quiesce` y `destroy` | D-11, D-25, D-55, D-56, D-58 |
| `servicio.c/.h` | Operaciones del servicio `task` (las llama el demultiplexor generado), permisos, cola de fallos y bucle de recepción | D-56, D-58, D-29 |
| `cpio.c/.h` | Parser CPIO *newc*; sin seL4, probado en el host | D-53 |
| `elf.c/.h` | Validación de ELF64, segmentos, permisos, frames y símbolos; sin seL4, probado en el host | D-53 |
| `vtx_probe.c/.h` | Sonda VT-x de S1 (B); revoca su untyped al terminar | — |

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
- Un fallo con `tid` = 0 es de un servidor (solo ellos usan tid 0): se imprime
  `S3 FALLO SERVIDOR <nombre>` y se llama a `seL4_DebugHalt`.
