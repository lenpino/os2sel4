# Spec SK: nomenclatura `kal42`

- Estado: aprobada para implementar (21 de octubre de 2026), después de
  cerrar ST y su enmienda E1, y antes de S10.
- Depende de: ST cerrada con su enmienda E1 (D-215). Desbloquea: S10 (nace con los nombres nuevos).
- Decisiones aplicables: D-98, D-143, D-181 a D-185, D-214.

SK renombra los identificadores de la capa entre el kernel y las
personalidades con el prefijo `kal42` (D-214). Es un cambio mecánico: no
cambia comportamiento, y la prueba de ello es la comparación sin
diferencias contra la línea base.

## Alcance

- **Capa `kal42`:** `roottask/`; `servers/memory`, `servers/objects`,
  `servers/proc`, `servers/time`, `servers/console`; `lib/srvloop`,
  `lib/transport-sel4`, `lib/clock`, `lib/boot`, `lib/uart`, `lib/sel4arch`,
  `lib/objclient`, `lib/objref`; los stubs de `idl/core/`.
- **Fuera:** `servers/os2`, `lib/os2mem`, `lib/os2exec`, `lib/lx`,
  `lib/guestmem`, `monitor/`, `guest/`, `idl/os2/`, `api/`, los directorios,
  `GEN_`/`gen_`, las variables del build del proyecto (`OS2SEL4_CONFIG`,
  `OS2SEL4_IMAGE`, `OS2SEL4_KERNEL`, `OS2SEL4_CONTAINER`, `OS2SEL4_GCC`,
  `OS2SEL4_READELF` y similares) y el nombre del proyecto.
- Un identificador que use tanto la capa `kal42` como la personalidad
  (por ejemplo, la salida de depuración o la página de arranque) es de la
  capa `kal42`: la personalidad lo usa con el nombre nuevo.

## Reglas de nombres (D-214)

| Clase | Forma |
| --- | --- |
| Implementación en el servidor de una operación de `idl/core/` (hoy `<servicio>_<op>`) | `kal42_ipc_<servicio>_<op>` |
| Tipo o estructura generado de `idl/core/` que hoy no lleva `gen_`/`GEN_` | `kal42_ipc_<servicio>_<nombre>` |
| Cliente (`gen_<servicio>_<op>`), `_defer`/`_reply`, demultiplexor (`gen_<servicio>_demux`) y demás nombres `gen_`/`GEN_` | Sin cambio (espacio del generador, D-214, 4) |
| Función o tipo interno escrito a mano | `kal42_<nombre>` |
| Macro o constante interna | `KAL42_<NOMBRE>` |
| Público (OS Native ABI) | `kal42_` / `KAL42_` en `include/kal42/`; reservado, hoy vacío |
| Destino de CMake de una biblioteca de la capa | `kal42_<biblioteca>` |

Equivalencias principales (la tabla completa la produce R0):

| Antes | Después |
| --- | --- |
| `os2sel4_boot()` | `kal42_boot()` |
| `OS2SEL4_BOOT_*`, `OS2SEL4_PAGE_*` | `KAL42_BOOT_*`, `KAL42_PAGE_*` |
| `OS2SEL4_CLOCK_PAGE` | `KAL42_CLOCK_PAGE` |
| `OS2SEL4_NOTIFY_*`, `OS2SEL4_BADGE_*` | `KAL42_NOTIFY_*`, `KAL42_BADGE_*` |
| `os2sel4_puts`, `os2sel4_put_dec`, `os2sel4_put_hex`, `os2sel4_halt` | `kal42_puts`, `kal42_put_dec`, `kal42_put_hex`, `kal42_halt` |
| `io_write`, `objects_close`, `proc_create`, `time_wait_for` (stubs) | `kal42_ipc_io_write`, `kal42_ipc_objects_close`, `kal42_ipc_proc_create`, `kal42_ipc_time_wait_for` |

Precisión del 27 de octubre de 2026 (pregunta P1 de R0, aprobada por el
usuario): la versión inicial de esta spec pedía `kal42_ipc_` también para el
cliente y el demultiplexor, en contra de D-214 (4), que deja sin cambio el
espacio del generador, y de su propio ejemplo en D-214 (5) (`io_write` →
`kal42_ipc_io_write`, que es la implementación en el servidor). Rige D-214:
el prefijo se aplica solo a los nombres generados de `idl/core/` que hoy no
tienen prefijo.

## Requisitos

0. **R0. Línea base e inventario.** `scripts/ci.sh --run` sobre el último
   commit (ST cerrada) y copia de `out/ci/serial` en `out/baseline-SK/`, con
   el commit. Después, un inventario en `docs/specs/SK.md` («Inventario»):
   cada identificador `os2sel4_*`/`OS2SEL4_*` y cada stub de `idl/core/` con
   su componente, su clase (capa `kal42`, personalidad o build) y su nombre
   nuevo. **Detente y muéstrame el inventario antes de renombrar.**
1. **R1. `stubgen`:** prefijo `kal42_ipc_` para las implementaciones en el
   servidor de las operaciones de `idl/core/` y para los tipos generados de
   `idl/core/` que hoy no llevan `gen_`/`GEN_`; el cliente, `_defer`/`_reply`
   y el demultiplexor conservan sus nombres `gen_` (D-214, 4); `idl/os2/` sin
   cambios; pruebas de `stubgen` actualizadas; llamadas ajustadas.
2. **R2. Identificadores escritos a mano** de la capa según el inventario,
   incluidos los usos desde la personalidad.
3. **R3. Destinos de CMake** de las bibliotecas de la capa.
4. **R4. Regla estática** en `scripts/ci.sh` (prueba del host): ningún
   `os2sel4_`/`OS2SEL4_` en los archivos de la capa `kal42`, salvo las
   variables del build listadas en el inventario; ninguna implementación de
   una operación de `idl/core/` sin `kal42_ipc_`. `include/kal42/` se crea con un
   README que lo reserva para el OS Native ABI.
5. **R5. Cierre:** `ci.sh --run`, `scripts/compare-baseline.py
   out/baseline-SK/serial out/ci/serial` con 0 diferencias y sin máscaras
   nuevas, README de los componentes y `CLAUDE.md` si menciona nombres
   viejos, `docs/arquitectura.md`, «Resultado».

## Criterios de aceptación

1. 0 diferencias contra `out/baseline-SK` en todos los archivos de COM1 y
   COM2, con las máscaras vigentes de ST y sin máscaras nuevas.
2. La regla estática pasa y falla con un identificador viejo agregado a
   propósito (prueba del host).
3. `scripts/ci.sh --run` termina con `ci: OK`.

## Riesgos

- Si un identificador no encaja claramente en una clase, detente y
  pregunta; no lo decidas tú.
- Las decisiones anteriores conservan los nombres históricos (D-214, 5): no
  edites `docs/decisiones.md`.

## Inventario

(Lo completa R0.)

## Decisiones de implementación aceptadas

(Se completa al cerrar SK.)

## Resultado

(Se completa al cerrar SK.)
