# servers/time

Servidor `time` del núcleo (Spec ST; D-187 a D-191): dueño del reloj
monotónico del sistema y único escritor de la página de hora
(`KAL42_CLOCK_PAGE`, `lib/clock`). `instant` son los nanosegundos desde la
calibración en el arranque. Es el primero en el orden de arranque y no llama a
ningún servidor (`calls` vacío, D-201).

| Archivo | Contenido |
| --- | --- |
| `time.c` | Código neutro: calibración y publicación de la página antes de `task.ready`, línea de COM2, sonda de la IRQ, servicio `time` (`idl/core/time.toml`) y `proclife.exit`. |
| `alarmas.c`, `alarmas.h` | Ranuras de alarma neutras, una por servidor cliente (por id de servidor, 0 a 15): el instante de la alarma vigente o 0; probadas en el host en `test/time/` (incluida una propiedad contra un modelo de referencia con semilla fija). |
| `plazos.c`, `plazos.h` | Cola de plazos neutra, ordenada por vencimiento (los empates conservan el orden de llegada), de capacidad `max_tasks × max_threads`; desde la corrección del 2 de diciembre de 2026, también la sonda de la IRQ (`plazos_sonda`). Probada en el host en `test/time/`. |
| `late.c`, `late.h` | Diagnosis of late waits (I-8 of `docs/incidencias.md`): neutral, tested on the host in `test/time/test_late.c`. See «Late waits» below. |
| `arch.h` | Interfaz de arquitectura: contador (`arch_counter_calibrate`, `arch_counter_invariant`) y temporizador *one-shot* (`arch_timer_arm`, `arch_timer_disarm`, resolución y máximo). |
| `arch/x86_64/pit.c` | PIT 8254 a 1 193 182 Hz: calibración del TSC con el canal 2 (ventana de 50 ms, tres veces, mediana), canal 0 en modo 0 hasta 54 ms y TSC invariante (CPUID `80000007h`, EDX bit 8). |

## Recursos (`servers.toml`)

- `ioports = [[0x40, 0x43], [0x61, 0x61]]`: el rango 0 (canales y registro de
  modo) en `GEN_SLOT_IOPORT_RANGE(0)` y el puerto 0x61 (compuerta del canal 2
  y su salida) en `GEN_SLOT_IOPORT_RANGE(1)`.
- `irq = { ioapic = 0, pin = 2 }`: la root task emite el manejador
  (`seL4_IRQControl_GetIOAPIC`, *seL4 Reference Manual* 16.0.0, §10.4.1.1,
  p. impresa 112; flanco y nivel alto) en `GEN_SLOT_IRQ` y lo asocia a la
  notificación del servidor con el bit `KAL42_NOTIFY_IRQ`. En QEMU y Fusion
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
   `time: irq pin=<pin> observada` o `sin interrupción en 100 ms`. Desde H6
   (decisión de la detención de R2), una interrupción que llega antes de
   1 ms se confirma y se descarta, con la línea `time: irq temprana
   descartada`, y la sonda sigue esperando una que llegue a tiempo
   (`plazos_irq_a_tiempo`). Antes registraba `observada antes del plazo`,
   que apareció dos veces en B (intento 1 de la línea base de H6 y `sm` en
   la corrida de R3).

   **Corrección del 2 de diciembre de 2026 (fuera de una spec).** La sonda
   falló dos veces con «sin interrupción en 100 ms»: en el primer intento de
   `ci.sh --run` de H7b R1 (`test-h7`) y en el tercero de H7b R2
   (`test-s11n`). Los registros están en
   `docs/investigacion/h7b/2026-12-01-r1/os2sel4/ci-intento1.txt` y
   `docs/investigacion/h7b/2026-12-02-r2/os2sel4/ci-intento3.txt`. En los dos,
   «irq temprana descartada» precede a «sin interrupción en 100 ms».
   **Hipótesis, no verificada:** desde `d529a7e`, la sonda tomaba su inicio
   después de armar el temporizador, así que la interrupción buena podía
   parecer temprana. La sonda la descartaba y se quedaba sin otra, porque el
   canal 0 se arma para una sola interrupción. Cambios:
   - el inicio de cada armado (t0) se toma antes de armar;
   - después de descartar una interrupción temprana, la sonda vuelve a armar
     el temporizador, con un t0 nuevo;
   - la línea pasa a ser `time: irq temprana descartada us=<n>`, con los µs
     medidos desde t0;
   - el límite total sigue en 100 ms, contado desde el primer t0;
   - hay como máximo 3 rearmes. Si llega otra interrupción temprana después
     del tercero, la sonda termina con `sin interrupción en 100 ms`, así que
     nunca se rearma sin fin.

   La lógica está en `plazos_sonda` (`plazos.c`), con pruebas del host del
   orden de t0, del rearme, del tope de rearmes y del límite total
   (`test/time/test_plazos.c`). Una corrida en verde no prueba que el fallo
   desapareció. Si vuelve a aparecer, la medición en µs servirá para
   confirmar o descartar la hipótesis. Es la incidencia I-1 de
   `docs/incidencias.md`.
3. `task.ready` y `srv_loop`.

## Servicio

- `now` devuelve `clock_now()`; `info`, la resolución del temporizador
  (839 ns, un tic del PIT redondeado hacia arriba) y la fuente (1, TSC
  calibrado con el PIT).
- `wait_until(instant)` y `wait_for(duration)` (este último satura en el
  mayor `instant`): un plazo ya alcanzado responde `OK` de inmediato; si no,
  la respuesta se difiere (D-200) y el plazo entra en la cola. Cola o banco
  llenos: `QUOTA_EXCEEDED`. El banco (`deferred_slots` = 1024) y la cola
  tienen la misma capacidad.
- Vencimientos: el canal 0 se arma con `min(plazo − ahora, 54 ms)`; cada
  interrupción reconoce la IRQ, responde `OK` a los plazos vencidos y vuelve a
  armar. Si el canal 0 vence un poco antes que el TSC, se arma por el resto:
  ningún plazo responde antes de tiempo.
- `cancel(procid, tid)` (solo la personalidad y `proc`, `callers`): la espera
  de ese hilo responde `INTERRUPTED`; sin espera, `NOT_FOUND`.
- `drop(procid, tid)` (desde S13, R3; D-252; los mismos `callers`): la espera
  pendiente de un hilo detenido para siempre (`task.stop_thread` ya
  respondió) sale de la cola y su ficha se libera con `gen_defer_drop`, sin
  responder, porque el kernel ya borró la cap de respuesta de un TCB
  suspendido (D-200); se recalcula el temporizador. Sin espera, `NOT_FOUND`.
  La lógica es `plazos_descartar_hilo` (`plazos.c`), probada en el host.
- `alarm(instant)` (Spec SM, R1; D-218; solo la personalidad, `callers`; nunca
  difiere): arma la alarma del servidor que llama, que se identifica por su id.
  Cada llamada reemplaza la alarma vigente de ese servidor; `instant` = 0 la
  cancela; un instante ya alcanzado (también el igual a «ahora») no se guarda:
  `time` señala de inmediato. Al vencer, la ranura queda vacía antes de la
  señal, de modo que cada armado señala como máximo una vez. La señal es
  `transport_signal(GEN_SLOT_NOTIFY_ALARM(id))` (fachada de
  `lib/transport-sel4`, D-244): la cap es la notificación del servidor cliente
  con badge `KAL42_NOTIFY_ALARM` (bit 4 = `0x10`), que la root task acuña en el
  CNode de `time` para cada servidor que puede llamar a la operación (campo
  `alarm_client` de la tabla de arranque, generado desde los `callers` de
  `alarm`). El mismo canal 0 sirve a plazos y alarmas: se arma para el más
  próximo de los dos. `time` no guarda estado por proceso para las alarmas:
  `proclife.exit` no cambia. Una alarma puede llegar «obsoleta» (el cliente la
  reemplazó o canceló mientras la señal viajaba): el gancho del cliente
  compara con su estado vigente. Las señales de seL4 se acumulan en la palabra
  de la notificación, así que no se pierden.
  Retraso medido (imagen `st`, segundo cliente `stsrv`, alarma a 30 ms con
  `lib/clock`, VMware Fusion, nueve corridas del 5 de noviembre de 2026): la
  señal llegó entre 84 y 150 µs después del instante armado. Es una medida de
  esta máquina, no un contrato; la prueba tolera 20 ms.
- `proclife.exit(procid)` (solo `proc`; `exit_order` = 0, antes de `objects` y
  de memoria): descarta las esperas del proceso sin responder
  (`gen_defer_drop`, precisión de D-200) e informa `OK`, también para un
  proceso sin esperas.

## Late waits (I-8; diagnosis only)

Added in the maintenance after D-342 to tell an interrupt of the PIT that
was never delivered from a stop of the VM by the host (I-8). It changes
neither when a wait is answered nor how the PIT is armed: `programar`
computes the same count as before (`arch_timer_count`, the computation that
`arch_timer_arm` already did) and `late.c` only records it.

- **What is recorded in memory.** For the last load of channel 0: its
  instant (TSC), its count in ticks of the PIT and in ns, and who armed it:
  `irq` (`despertar`, after an interrupt) or the request (`wait`, `cancel`,
  `drop`, `alarm`, `exit`). When a request arms the PIT while the previous
  load is still armed, has received no interrupt and its count already
  ended, the time since that end is kept as «expired without an interrupt»;
  it is carried over further loads until the next interrupt.
- **Two thresholds** (since the review of I-8 of 25 December 2026). The
  class is decided by `LATE_THRESHOLD_NS`, as before: two ticks of the grid
  of the OS/2 personality (`os2_timer_interval` of `servers.toml`, 31 ms,
  so 62 ms; D-215), the unit in which the delay of I-8 was seen. Whether a
  line is written is decided by `LATE_LINE_THRESHOLD_NS`: five ticks of the
  same grid, 155 ms. The class of an event is the same as before the
  change.
- **The line threshold is provisional.** It makes less frequent the lines of
  `time` that cut a line of another task (I-8, «The diagnosis can cut a line
  of a probe»). It does **not** correct their cause: COM2 is still written
  one character at a time (`kal42_puts`) by several tasks, so a line of
  `time` can still cut another one.
- **When a line is written.** Only a deferred wait answered more than
  155 ms after its deadline. A wait answered more than 62 ms and not more
  than 155 ms late writes nothing: it is counted in `menores`, and its delay
  in `menores_max_us` if it is the largest. At most 4 event lines per boot,
  then one line `time: medida tarde limite lineas=4`, then nothing; the
  minor waits do not count for that limit, and they go on being counted
  after it.
- **The line.** `time: medida tarde clase=<c> retraso_us=<answer − deadline>
  armado=<origin of the last load> cuenta=<ticks> cuenta_us=<count>
  desde_carga_us=<answer − load> vencida_sin_irq_us=<expired without an
  interrupt> edad_ms=<clock of time at the answer> menores=<minor waits so
  far> menores_max_us=<the largest of them>`. All times come from the TSC.
  `edad_ms` counts from the calibration of the TSC at the boot of `time`
  (instant 0 of the clock), not from the power-on of the VM: the firmware,
  the kernel and the boot of the root task before it are not in it.
  `menores` and `menores_max_us` count since the boot of `time`; in a boot
  without an event line they are not seen, because no other line or
  operation shows them.
- **In a deferred wait, only an interrupt answers it** (`despertar`). What a
  request can do is arm the PIT again; `armado` says whether the interrupt
  that answered came from a load of the interrupt chain or from a load made
  by a request.
- **Checks.** `scripts/time_comprobar.py` accepts these lines anywhere after
  the boot lines, checks their form and number and adds «aviso: <n> esperas
  tardías (I-8)» to its summary; `scripts/compare-baseline.py` drops them;
  `scripts/ci.sh` repeats each one in its summary as
  `aviso: <config>-<suite>.com2.log: <line>`, without failing.

What each class allows to conclude, and what it does not:

| Class | Condition | Allows to conclude | Does not allow to conclude |
| --- | --- | --- | --- |
| `perdida` | `vencida_sin_irq_us` above the threshold | The count of an earlier load ended that long before a request armed the PIT again, and `time` processed no interrupt in between: the interrupt was not delivered to `time` in that time. The wait was answered only because a request armed the PIT again (`armado` names it). | Where the interrupt was lost: the virtual PIT, the IOAPIC, the hypervisor or the kernel. It does not exclude a stop of the VM if, after the stop, a request reached `time` before the pending interrupt was delivered. |
| `irq_tardia` | `desde_carga_us − cuenta_us` above the threshold, and not `perdida` | `time` processed the interrupt of the last load that long after the end of its count, and no request armed the PIT in between. It was delayed, not lost. | Where the delay was. There are three candidates: the host stopped the VM; the virtual hardware delayed the interrupt; or `time` did not get the processor, because a thread of the guest of the same or higher priority, or the kernel, kept it. The root task keeps the priority of the initial thread, above the 200 of `time`. From inside the guest the three look the same; the first two need evidence from the host, the third the activity of the guest at that moment. |
| `a_tiempo` | neither of the two | The interrupt arrived on time for its load, but that load ended after the deadline: the delay is in what was armed, a defect of the queue or of `programar`, or a jump of the TSC between loads. A lost or late interrupt is not the cause. | Which of those it was. |

- **No line** while a test shows a late `DosSleep`: the answer of `time`
  was not more than the threshold late, so the delay is after the answer
  (the reply, the monitor or the personality) or before the request. It does
  not say where.
- **Limits.** If the host stops the VM and the TSC does not advance during
  the stop, the delay does not show at all. The line threshold hides delays
  of up to 155 ms, except in the counters of the next event line. The class looks only at the last load and at the overdue time
  carried since the last interrupt.
