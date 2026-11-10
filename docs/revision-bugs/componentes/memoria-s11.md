# Mapeo de ventanas de transferencia de S11

## BUG-007 — P2: con 8 ranuras, dos procesos compiten por la misma tabla del servidor

Estado actual: **cerrado y verificado en host**, corregido en `5fd1297`.
Véase la [verificación de cierre](../cierre-s11-2026-11-10.md).
La evidencia que sigue corresponde a `31b572c`, antes de la corrección.
Introducido en `d0f46c2`, S11 R1.
Cruce con spec: S11 R1, creación de ventanas, y configuración admitida por
`stubgen`. No falla el control con las 16 ranuras de la configuración actual.

Ubicación: [servers/memory/mapeo.c:479](../../../servers/memory/mapeo.c#L479).
`xfer_tablas` guarda las tablas de nivel 1 del servidor en cada proceso,
`m->xfer_srv_table_1`, aunque procesos diferentes pueden compartir la región
de 2 MB que cubre una tabla. La dirección se calcula con
`pid × max_threads × 128 KB`, sin redondear el comienzo de cada proceso a 2 MB.
El modelo admite `max_threads` entre 2 y 16.

### Reproducción

Dentro del contenedor ejecutar `python3 test/review/s11_tables.py`.

1. Generar desde la IDL actual una configuración con `max_threads = 8`.
   `stubgen` la acepta sin modificar otras opciones.
2. Crear espacios nativos de PID 2 y PID 3 y la ventana de la ranura 1 de ambos.
3. Hacer que el simulador rechace una nueva tabla de nivel 1 si ya hay una
   en esa región del mismo VSpace, como exige el kernel.
4. Repetir en otro ejecutable con `max_threads = 16` como control.

Observado en `out/review-s11/tables-8/result.log`:

```text
max_threads=8 pid2=OK pid3=INTERNAL server_regions=6000200000,6000200000
```

Control en `out/review-s11/tables-16/result.log`:

```text
max_threads=16 pid2=OK pid3=OK server_regions=6000400000,6000600000
```

### Evidencia y límite de la simulación

El backend existente registra tablas por cap, pero permite que dos tablas
distintas se declaren mapeadas sobre la misma región del mismo servidor. El
reproductor reutiliza el backend y añade exclusivamente la comprobación de
ocupación en `arch_table_map` para `OBJ_HOST_TABLE_1`.

La fuente local de seL4, `kernel/seL4/src/arch/x86/kernel/vspace.c`, función
`decodeX86PageTableInvocation`, rechaza un PDE presente con `seL4_DeleteFirst`.
`estado_de` convierte ese error en `OS_INTERNAL`. La regla adicional del
reproductor refleja esa precondición; no simula una política nueva de S11.
No se ejecutó esta configuración en una máquina virtual.

### Impacto

Una configuración que el generador acepta no puede crear la ventana del
segundo proceso de este caso. La creación del hilo o proceso falla al intentar
arrancarlo con su ventana. El defecto depende de la configuración: las 16
ranuras actuales separan los bloques por proceso en regiones distintas y
ocultan esta colisión. La corrección debe asegurar una sola tabla por región
del servidor o rechazar de forma explícita configuraciones que no pueda mapear.
