# servers/time

Servidor `time` del núcleo (Spec ST; D-187 a D-191): dueño del reloj
monotónico del sistema y único escritor de la página de hora
(`OS2SEL4_CLOCK_PAGE`, `lib/clock`). `instant` son los nanosegundos desde la
calibración en el arranque. Es el primero en el orden de arranque y no llama a
ningún servidor (`calls` vacío, D-201).

| Archivo | Contenido |
| --- | --- |
| `time.c` | Código neutro: calibración y publicación de la página antes de `task.ready`, línea de COM2, sonda de la IRQ y servicio `time` (`idl/core/time.toml`). |
| `arch.h` | Interfaz de arquitectura: contador (`arch_counter_calibrate`, `arch_counter_invariant`) y temporizador *one-shot* (`arch_timer_arm`, `arch_timer_disarm`, resolución y máximo). |
| `arch/x86_64/pit.c` | PIT 8254 a 1 193 182 Hz: calibración del TSC con el canal 2 (ventana de 50 ms, tres veces, mediana), canal 0 en modo 0 hasta 54 ms y TSC invariante (CPUID `80000007h`, EDX bit 8). |

## Recursos (`servers.toml`)

- `ioports = [[0x40, 0x43], [0x61, 0x61]]`: el rango 0 (canales y registro de
  modo) en `GEN_SLOT_IOPORT_RANGE(0)` y el puerto 0x61 (compuerta del canal 2
  y su salida) en `GEN_SLOT_IOPORT_RANGE(1)`.
- `irq = { ioapic = 0, pin = 2 }`: la root task emite el manejador
  (`seL4_IRQControl_GetIOAPIC`, *seL4 Reference Manual* 16.0.0, §10.4.1.1,
  p. impresa 112; flanco y nivel alto) en `GEN_SLOT_IRQ` y lo asocia a la
  notificación del servidor con el bit `OS2SEL4_NOTIFY_IRQ`. En QEMU y Fusion
  la IRQ 0 del PIT llega por el pin 2 (override de ISA de la MADT,
  `MADT_ISO source=0 gsi=2`); en C depende de la placa.

## Arranque y COM2

1. Calibra el TSC y publica la página con `instant` 0 en el contador leído
   al terminar. Registra
   `time: tsc hz=<calibrada> bootinfo_mhz=<valor o 0> invariante=<0|1>`;
   `bootinfo_mhz` es la frecuencia que informa el kernel
   (`SEL4_BOOTINFO_HEADER_X86_TSC_FREQ`), que la root task deja en la página de
   arranque (`counter_mhz`, versión 3). Sin TSC invariante registra además
   `time: aviso: el contador no es invariante` y sigue (D-189).
2. Sonda de la IRQ: desarma el canal 0, descarta lo pendiente, lo arma a
   1 ms y espera el bit de la notificación hasta 100 ms. Registra
   `time: irq pin=<pin> observada` (o `observada antes del plazo`, o
   `sin interrupción en 100 ms`).
3. `task.ready` y `srv_loop`.

## Servicio

`now` devuelve `clock_now()`; `info`, la resolución del temporizador
(839 ns, un tic del PIT redondeado hacia arriba) y la fuente (1, TSC
calibrado con el PIT). Las esperas, `cancel` y `proclife` llegan en R3.
