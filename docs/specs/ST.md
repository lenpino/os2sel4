# Spec ST: servicio de tiempo del núcleo

- Estado: implementada (25 de octubre de 2026). Aprobada el 20 de octubre de
  2026, después de S9; precisada ese día tras cerrar S9 («Precisiones tras S9»).
- Depende de: SP, S9 (respuesta diferida en `srvloop`, protocolo
  `proclife`). Desbloquea: S10 (`DosSleep` en programas multihilo) y los
  temporizadores de la API.
- Decisiones aplicables: D-25, D-55 a D-57, D-106, D-109, D-115, D-127 a
  D-129, D-143, D-153, D-181 a D-183, D-186 a D-192.

ST agrega el servidor `time`, dueño del reloj monotónico del sistema y de
los plazos, y la hora mapeada: una página de solo lectura en todas las tareas
que permite leer el reloj sin IPC. Clientes OS/2: `DosSleep` y
`QSV_MS_COUNT`.

## Decisiones

| ID | Resumen |
| --- | --- |
| D-187 | Kernel sin MCS. |
| D-188 | Servidor `time` del núcleo, primero en el arranque, backend en `arch/x86_64/`. |
| D-189 | TSC calibrado con el PIT (canal 2) para `instant`; PIT canal 0 *one-shot* por IOAPIC para los plazos. |
| D-190 | `now`, `wait_until`, `wait_for`, `cancel`, `info`; esperas diferidas; `proclife`; página de hora mapeada y `lib/clock`. |
| D-191 | `DosSleep` declarativo; `DosSleep(0)` = `yield` local del monitor; `QSV_MS_COUNT` con `lib/clock`; sonda `TIEMPO`. |
| D-192 | Orden SP, S9, ST, S10; temporizadores de la API y hora civil fuera. |

Relación con OS/2 PPC: coincide (ver la sección del punto 2 en
`docs/decisiones.md`).

## Objetivo y alcance

- **Incluye:** `servers/time/` (neutro) y `servers/time/arch/x86_64/`
  (TSC, PIT, IOAPIC); `idl/core/time.toml`; entrada en `servers.toml` con
  recursos `ioports` e `irq`; la página de hora (`OS2SEL4_CLOCK_PAGE`) en la
  root task; `lib/clock/` y `lib/clock/arch/x86_64/`; enmienda del mapa
  (`DosSleep`, acción `yield`); `QSV_MS_COUNT` en el servidor OS/2; cliente
  nativo de prueba (D-101); sonda `TIEMPO` (grupo F de S0).
- **Excluye:** `DosStartTimer`, `DosAsyncTimer`, `DosStopTimer`; hora civil
  y RTC; HPET; varios núcleos; lectura del reloj desde el invitado OS/2
  (las aplicaciones usan la API).

## Modelo

### Componentes

| Componente | Responsabilidad |
| --- | --- |
| `servers/time/` | Bucle del servicio `time`; cola de plazos; respuestas diferidas; escritor único de la página de hora. |
| `servers/time/arch/x86_64/` | Calibración del TSC con el PIT canal 2; disparo *one-shot* del canal 0; IRQ 0 por IOAPIC; comprobación de TSC invariante. |
| `lib/clock/` | Lectura de la página de hora con protocolo de secuencia; `clock_now()` y conversiones de `duration`. Sin IPC. |
| `lib/clock/arch/x86_64/` | Lectura del contador (`rdtsc`). |
| Root task | Crea el frame de la página de hora antes del primer servidor; lo mapea con escritura en `time` y en solo lectura en toda tarea, en `OS2SEL4_CLOCK_PAGE`. |
| Monitor | Acción local `yield` (`seL4_Yield`) para `DosSleep(0)`. |
| Servidor OS/2 | `QSV_MS_COUNT` con `clock_now()`. |

### Página de hora (D-190)

- Dirección fija `OS2SEL4_CLOCK_PAGE` = `0x7FFFE000` en todas las tareas
  (`lib/boot/os2sel4_boot.h`), debajo de la página de arranque.
- Formato (todos los campos de 64 bits salvo indicación; versión 1):

| Offset | Campo | Significado |
| --- | --- | --- |
| 0x00 | `magic` (u32), `version` (u32) | Identificación; la versión cambia si cambia el formato |
| 0x08 | `seq` | Contador de secuencia: impar mientras `time` escribe |
| 0x10 | `counter_base` | Valor del contador en la calibración |
| 0x18 | `ns_base` | `instant` en `counter_base` |
| 0x20 | `mult` (u32), `shift` (u32) | `ns = ns_base + ((counter − counter_base) × mult) >> shift`, con producto de 128 bits |
| 0x28 | `counter_hz` | Frecuencia calibrada del contador |
| 0x30 | `flags` (u32) | Bit 0 válido; bit 1 contador invariante |

- `time` escribe la página antes de `task.ready`. Un lector que encuentra
  el bit «válido» en 0 recibe `NOT_SUPPORTED` de `clock_now()`; no ocurre
  después del arranque de `time`, que es el primer servidor.
- `seq` permite recalibrar en el futuro; en ST la página se escribe una
  sola vez.

### Servicio `time` (D-190)

| Operación | Entrada | Salida | Estados |
| --- | --- | --- | --- |
| `now` | — | `instant` | `OK` |
| `wait_until` | `instant` | — | `OK`, `INTERRUPTED`, `QUOTA_EXCEEDED` (cola llena) |
| `wait_for` | `duration` | — | ídem |
| `cancel` | `procid`, `tid` (u32) | — | `OK`, `NOT_FOUND`, `ACCESS_DENIED` |
| `info` | — | `resolution` (`duration`), `source` (u32) | `OK` |

- Clientes: hilos OS/2 (por el monitor), procesos nativos y servidores.
  `cancel` declara `callers = ["personality", "proc"]` en
  `idl/core/time.toml`; las demás operaciones no declaran `callers` y
  siguen con `clients` de `servers.toml`. `time` no llama a ningún
  servidor (`calls` vacío, D-201).
- Un plazo vencido o ya pasado responde de inmediato. Despertar en el plazo
  o después; sin cota superior contractual.
- Capacidad de la cola: `max_tasks × max_threads` de `servers.toml`.
- `proclife.exit(procid)`: descarta los plazos del proceso sin responder.
  `time` declara `implements = ["proclife"]` con `exit_order` = 0 (antes
  de `objects`, que tiene 1, y de memoria, que tiene 2) y `calls` vacío.
  `proc` agrega `time` a su `calls`, porque le llama `proclife.exit`.
  `time` arranca primero; si `stubgen` no admite `boot_order` = 0, se
  renumera el orden de los demás y se informa como decisión de
  implementación.
- Las esperas usan la respuesta diferida de S9.

### Backend x86_64 (D-189)

- Recursos en `servers.toml`: `ioports = [[0x40, 0x43], [0x61, 0x61]]` e
  `irq = { ioapic = 0, pin = 2 }`. En QEMU y Fusion la IRQ 0 del PIT llega
  por el pin 2 del IOAPIC (override de ISA en la MADT); si la sonda de R2
  muestra otro pin, se detiene y se pregunta. Nota para C: el pin depende
  de la placa.
- Calibración: canal 2 del PIT, ventana de 50 ms, tres repeticiones; se
  toma la mediana. COM2 registra
  `time: tsc hz=<calibrada> bootinfo_mhz=<valor o 0> invariante=<0|1>`.
- Vencimientos: canal 0 en modo 0 (*one-shot*), recargado con
  `min(plazo − ahora, 54 ms)` en ticks de 1 193 182 Hz.

### Clientes OS/2 (D-191)

- `api/doscalls.toml`: `DosSleep` (ordinal 229; *OS/2 Debugging Handbook*,
  SG24-4640, tabla de ordinales de DOSCALLS; agregar la fila a
  `docs/fuentes.md` con la firma del *Control Program API*) con
  `op = "time.wait_for"`, conversión de `msec` (u32) a `duration` (× 10^6)
  y `special = [{ param = "msec", value = 0, op = "monitor.yield" }]`.
- `stubgen` admite el destino reservado `monitor.yield` (acción local del
  monitor, sin IPC; devuelve 0).
- `INTERRUPTED` → 95 en `api/errors.toml` (fila con fuente).
- `os2sys.query_sysinfo`: índice 14 = `(clock_now() / 10^6) mod 2^32`.

### Sonda `TIEMPO` (enmienda de S0, grupo F)

Dual. Registra `DosQuerySysInfo(14)` antes y después de `DosSleep(0)`,
`DosSleep(1)`, `DosSleep(10)` y `DosSleep(100)` (diferencias en ms), el
menor paso observable de `QSV_MS_COUNT` en una espera activa de 200 ms, y
`QSV_TIMER_INTERVAL`. La comparación dual excluye los valores absolutos y
acepta en os2sel4 diferencias mayores o iguales al pedido.

### Precisiones tras S9 (20 de octubre de 2026)

- **Regresión con la línea base** (como en S9, con
  `scripts/compare-baseline.py`): COM1 idéntico en todas las pruebas. En
  COM2 se admiten, como máscaras de ST documentadas en el encabezado del
  comparador, la línea de `time` listo y la línea de calibración
  `time: tsc …` (sus valores varían entre corridas). Toda otra diferencia se
  justifica antes de agregar una máscara; si aparece, se detiene y se
  pregunta.
- **Latencia de carga (D-201):** en `s9p`, el servidor OS/2 registra en
  COM2, con `lib/clock`, el tiempo de cada `os2_exec` y el tiempo desde que
  recibe un `os2sys.query_sysinfo` hasta que responde mientras se cargan
  los demás procesos. `ci.sh` no impone un umbral: los valores se informan
  en «Resultado» y deciden si hace falta revisar D-201.
- **`OS2SEL4_NOTIFY_PROC`** sigue sin productor hasta el hito 6; ST no lo
  usa.

## Pruebas

- **Host:** `lib/clock` (conversión con `mult` y `shift`, protocolo de
  secuencia con escritor simulado, desborde); cola de plazos de
  `servers/time` (orden, cancelación, `proclife`, cola llena).
- **Imagen ST (A y B), proceso nativo:** `now` crece; `clock_now()` y
  `time.now` difieren en menos de 1 ms; `wait_for(10 ms)` y
  `wait_until(now + 50 ms)` despiertan en o después del plazo y antes de
  plazo + 20 ms (tolerancia de prueba, no contractual); `cancel` desde un
  servidor de prueba produce `INTERRUPTED`; la terminación de un proceso con
  una espera pendiente no deja plazos.
- **B, OS/2:** `test-s6b.sh` con un invitado que llama a `DosSleep(0)`,
  `DosSleep(50)` y lee `QSV_MS_COUNT`; se compara con `TIEMPO`.
- **Regresión:** `scripts/ci.sh --run`.

## Requisitos

0. **R0. Línea base y sonda `TIEMPO`.** Antes de cualquier cambio,
   `scripts/ci.sh --run` sobre el último commit (S9 cerrada) y copia de
   `out/ci/serial` en `out/baseline-ST/`, con el commit. Después, la sonda
   `TIEMPO` en `test/s0/` y en `S0.CMD F`.
1. **R1. Página de hora:** root task, `OS2SEL4_CLOCK_PAGE`, `lib/clock`.
2. **R2. Servidor `time`:** IDL, `servers.toml` (también el recurso `irq`
   en `stubgen` y en la root task, nombre reservado por D-64), calibración,
   `now`, `info` y escritura de la página; sonda de IRQ (pin observado en
   COM2). `time` entra en los `servers.toml` de todas las imágenes de
   prueba con el id y el orden de producción, como `proc` en S9.
3. **R3. Plazos:** PIT canal 0, cola, `wait_until`, `wait_for`, `cancel` y
   `proclife` (con los mecanismos de S9).
4. **R4. Cliente nativo** y prueba de imagen ST en A y B.
5. **R5. Fachada OS/2:** `DosSleep`, `yield`, `INTERRUPTED` → 95,
   `QSV_MS_COUNT`; invitado de prueba en `test-s6b`.
6. **R6. Cierre:** medición de la latencia de carga del servidor OS/2
   (D-201; riesgo de S9) con `lib/clock` sobre la imagen `s9p` («Precisiones
   tras S9»), `ci.sh --run`, comparación con `out/baseline-ST`, README,
   `docs/arquitectura.md`, «Resultado».

## Criterios de aceptación

1. Las pruebas del host y la imagen ST pasan en A y B.
2. `test-s6b.sh B` pasa con el invitado de tiempo.
3. COM2 informa la calibración y ningún aviso inesperado.
4. `scripts/ci.sh --run` termina con `ci: OK`.

## Riesgos y preguntas abiertas

- **TSC en A (QEMU con hvf o TCG):** puede no ser invariante; se acepta
  con aviso y tolerancias de prueba amplias en A.
- **PIT en C:** si el chipset lo desactiva, hace falta HPET (decisión
  nueva).
- **Respuesta diferida y `proclife`:** dependen de S9; si S9 cambia su
  forma, se enmienda ST antes de implementarla.

## Decisiones de implementación aceptadas

(Se completa al cerrar ST.) Las marcadas «usuario» las decidió el usuario
durante la implementación.

1. **Líneas de `time` en COM2 y máscaras de ST (usuario, R2).** Además de
   «S3 servidor time listo» y «time: tsc …», `time` registra
   «time: irq pin=<n> observada» (sonda de la IRQ, en todas las imágenes) y,
   sin TSC invariante, «time: aviso: el contador no es invariante» (en A).
   `scripts/compare-baseline.py` quita las cuatro líneas (máscaras de ST,
   documentadas en su encabezado) y cada una se compensa con
   `scripts/time_comprobar.py`, que todo `test-*.sh` corre antes de pasar
   (`time_ok` de `scripts/common.sh`; pruebas en
   `test/host/test_time_comprobar.py`): la línea de calibración, una vez y
   primero, con `hz` > 0; el aviso si y solo si esa línea tiene
   `invariante=0`, y nunca en B; la línea de la IRQ con el pin esperado por
   configuración (2 en A y en B); y «S3 servidor time listo». Cualquier otra
   línea que empiece con «time: » hace fallar la prueba.
2. **`gen_defer_drop` (usuario, R3; precisión de D-200).** `proclife.exit`
   descarta las esperas de un proceso sin responder con
   `gen_defer_drop(ficha)` de `lib/srvloop`: valida la generación (una ficha
   vieja o una ranura vacía no tienen efecto, es idempotente), borra la cap
   guardada con `seL4_CNode_Delete`, sube la generación de la ranura y la
   devuelve al banco. Prueba del host en `test/srvloop/` (con un
   `sel4/sel4.h` falso mínimo): tras un *drop*, una respuesta tardía con la
   misma ficha no tiene efecto y la ranura vuelve a estar disponible. S10
   (D-209) la usa para liberar las fichas de un proceso terminado.
3. **`exit_order` desde 0 (usuario, R3).** `RANGO_EXIT_ORDER` pasa a
   0..255: `time` = 0, `objects` = 1, memoria = 2. La ausencia sigue siendo
   `None`; ningún código trata el 0 de forma especial: los valores solo se
   comparan con `None` y entre sí, y la tabla generada de `proc`
   (`gen_proclife_order`) guarda ids de servidor (1 a 15), termina con un id
   0 que nunca es un servidor y se recorre por cuenta (`GEN_PROCLIFE_N`).
   Pruebas de `stubgen`: 0 aceptado, −1 y 256 rechazados, 0 duplicado
   rechazado.
4. **`QUOTA_EXCEEDED` de `DosSleep` y capacidad de `time` (usuario, R5;
   como D-209).** El `status_map` de `DosSleep` traduce `QUOTA_EXCEEDED` a 8
   (`ERROR_NOT_ENOUGH_MEMORY`), comentado en `api/doscalls.toml` como
   desviación documentada: el estado es inalcanzable por la invariante y la
   documentación de `DosSleep` solo lista 0 y 322. Si ocurriera, `time`
   registra «time: aviso: cola de plazos llena» en COM2 (que
   `time_comprobar.py` rechaza). `stubgen` falla si `deferred_slots` de
   `time` (la capacidad del banco y de la cola) es menor que el total de
   hilos posibles, `(max_tasks − 1) × max_threads` más un hilo por servidor
   (1014 en producción, con 1024 ranuras); pruebas en
   `tools/stubgen/tests/test_st.py`.
5. **Mapa (R5).** `stubgen` admite `scale` en un parámetro u32 hacia `u64` o
   `duration` (factor entero de 2 a 2^32 + 1, para que el producto quepa en 64
   bits; un u32 solo llega a `duration` con `scale`) y el destino reservado
   `monitor.yield` en `special` (acción local, sin IPC: el despacho llama al
   gancho `gen_monitor_yield()` del monitor, que hace `seL4_Yield`, y
   devuelve 0). `INTERRUPTED` → 95 ya era la traducción por omisión desde S8,
   con su fuente; `DosSleep` la usa sin redefinirla.
6. **Comparación de `TIEMPO` y variante `TIEMPOS` (usuario, R5).** Regla
   nueva `minimo <patrón> # D-nnn` en `scripts/s0-compare.py`, con la
   disciplina de `desvio`: el valor de os2sel4 debe ser al menos el campo
   `pedido` del mismo caso (que la sonda registra desde R5), sin tope
   superior; falla sin decisión citada, si el campo o su `pedido` no aparecen
   o si el valor es menor; normalizar una salida de ArcaOS la ignora. En
   `TIEMPO`: `minimo sleep*.dif # D-190` y `desvio paso.mediana 1|2 # D-191`
   (`desvio` admite desde ST valores alternativos separados por «|»);
   `QSV_TIMER_INTERVAL` se compara (310). El caso `paso` (usuario) toma 21
   lecturas de `QSV_MS_COUNT` separadas por `DosSleep(1)` y registra cada paso
   y la mediana: la primera versión, con espera activa, se agotó en ArcaOS
   (20 000 000 lecturas y 8 cambios; no registraba la duración, así que no se
   atribuye causa; salida del 25 de
   octubre de 2026 en `docs/investigacion/s0/2026-10-25/` y fila en
   `docs/fuentes.md`). `TIEMPOS.EXE` sale del mismo
   `tiempo.c` con `-DTIEMPO_S6B`, como `SYSINFQ`, y no entra en `S0.CMD`: es
   el invitado de `test-s6b` (caso 19, `DosSleep(0)` y `DosSleep(50)`);
   `s6b_comprobar.py` exige APIRET 0, la diferencia de al menos lo pedido y
   el `QSV_TIMER_INTERVAL` de la referencia de `TIEMPO`. `TIEMPO.EXE` es el
   caso 18, comparado con su referencia.
7. **Línea base encadenada tras R5 (usuario).** Dos corridas de
   `ci.sh --run` sobre 7ec37c3 difieren solo en campos variables: en COM1,
   `antes`, `despues` y los pasos `pNN` de `TIEMPO` y `TIEMPOS`, y `q14` de
   `SYSINFQ`; en COM2, las líneas «ST medida …» de la imagen `st` (además de
   «time: tsc …», ya enmascarada). Se encadena `out/baseline-ST-R5` (primera
   corrida, con `comparacion-con-baseline-ST.txt`: solo el código de la
   `DOSCALLS.DLL` de prueba corrido por el *stub* de `DosSleep`, `q14`
   distinto de 0 y los casos 18 y 19 de `s6b`). Desde ahí,
   `compare-baseline.py` aplica en COM1, solo a las líneas de las sondas de
   S0, `minimo` y `desvio` tal como `s0-compare.py` y, de las exclusiones,
   solo las nuevas `excluir variable` de `reglas.txt` (`sleep*.antes`,
   `sleep*.despues` y `paso.p[0-9][0-9]` de `TIEMPO`; en `SYSINFO`, solo el
   índice 14: los índices 15 a 21, 24 y 25 se revisaron uno por uno y no
   varían entre corridas, así que se comparan exactamente); la variante de
   `SYSINFQ` en `s9p` es `Q31`. En COM2, la máscara «ST medida …» queda
   compensada por `test-st.sh`, que exige las tolerancias de la spec en las
   seis medidas. Pruebas en `test/host/test_compare_baseline.py`.
8. **Latencia de la carga en el bucle (usuario, R6; D-201).** Con
   `OS2_MEDIDAS`, solo en la imagen `s9p`, el servidor OS/2 registra
   «os2: medida exec <NOMBRE> us=<n>» (duración de cada `os2_exec`) y
   «os2: medida query_sysinfo pid=<n> recepcion_ns=<t> espera_max_us=<n>
   atencion_us=<n>»: `espera_max_us` = recepción − fin del `os2_exec` de ese
   proceso, una cota superior del bloqueo que incluye el arranque del
   proceso; `atencion_us` = fin del manejador − recepción. El monitor
   registra el instante del envío de `DosQuerySysInfo` («monitor: medida
   query_sysinfo pid=<n> envio_ns=<t>», tomado antes del despacho y escrito
   después, para no demorar la petición), así que la espera exacta en la cola
   es recepción − envío. `scripts/latencia.py` (pruebas en
   `test/host/test_latencia.py`) imprime al final de `test-s9p.sh` el mínimo,
   la mediana y el máximo de cada medida, sin umbral. `compare-baseline.py`
   quita las líneas «os2: medida» y «monitor: medida» (máscara de ST).

## Resultado

Cerrada el 25 de octubre de 2026 (commits de R0, b050e1c, a R6; la
recolección de `TIEMPO` en 7ec37c3).

1. Pruebas del host en verde: `stubgen` (215 pruebas de Python, con
   `test_st.py`), `lib/clock` (53 comprobaciones), la cola de plazos de
   `time` (62), el banco de respuestas diferidas con `gen_defer_drop` (26),
   `DosSleep` en el despacho real, `minimo`, `desvio` con alternativas,
   `time_comprobar.py`, `compare-baseline.py` y `latencia.py` (82 pruebas de
   Python en `test/host`). Imagen ST en verde en A, A `--tcg` y B: seis casos
   en tres vueltas. En tres corridas, `wait_for(10 ms)` despertó a los
   10,13–11,24 ms en A y a los 10,08–10,11 ms en B, y `wait_until(ahora +
   50 ms)`, 0,39–1,32 ms después del plazo en A y 71–86 µs en B (tolerancia de
   la prueba: menos de 20 ms).
2. `test-s6b.sh B` en verde con los casos 18 (`TIEMPO.EXE`, igual a su
   referencia de ArcaOS con `minimo` y `desvio`: diferencias de 0, 1, 10 y
   100 ms frente a 0, 29, 31 y 129 en ArcaOS; mediana del paso 1 ms frente a
   31; `QSV_TIMER_INTERVAL` 310 en los dos) y 19 (`TIEMPOS.EXE`: 0 y 50 ms).
3. COM2 informa la calibración en cada imagen
   (en la corrida final, de 3 311 865 431 a 3 312 363 592 Hz en las 15
   imágenes, frente a 3309–3313 MHz del *bootinfo*), la IRQ por el pin 2 del IOAPIC en A y en B, y como único aviso
   el de TSC no invariante en A (QEMU con hvf y con TCG), previsto en
   «Riesgos»; `time_comprobar.py` lo exige solo con `invariante=0` y lo
   prohíbe en B.
4. `scripts/ci.sh --run` en el iMac: `ci: OK` en 6 min 45 s (test-host 36 s,
   build-A 93 s, build-B 134 s, run-A 21 s, run-B 121 s).

Regresión: contra `out/baseline-ST` (a5c4b89), COM1 igual en las 13 pruebas
hasta R4 y COM2 igual con las máscaras de ST. R5 cambia COM1 en tres clases
deterministas, registradas en
`out/baseline-ST-R5/comparacion-con-baseline-ST.txt` (código de la
`DOSCALLS.DLL` de prueba corrido, `q14` distinto de 0 y los casos 18 y 19 de
`s6b`); contra `out/baseline-ST-R5` (7ec37c3), la corrida final da 0
diferencias en los 30 archivos (decisión 7).

Latencia de la carga en el bucle (D-201, imagen `s9p` en B; decisión 8; sin
umbral). Corrida final (49 `query_sysinfo` de `SYSINFQ` y 15 `HELLO`, 17
`os2_exec`):

| Medida | Mínimo | Mediana | Máximo |
| --- | --- | --- | --- |
| `os2_exec` | 62 µs (la 17.ª, rechazada con `QUOTA_EXCEEDED`) | 1,94 ms | 1,97 ms |
| Espera en la cola (recepción − envío) | 11 µs | 13 µs | 25 µs |
| Espera máxima (recepción − fin de su `os2_exec`) | 4,0 ms | 178 ms | 242 ms |
| Atención del manejador | 4 µs | 9 µs | 18 µs |

En modo paralelo todas las cargas terminan antes de que el servidor atienda
su bucle, así que la espera en la cola es pequeña; la espera máxima la
dominan las cargas siguientes y la ejecución de los demás procesos. Una
corrida anterior dio `os2_exec` hasta 5,96 ms y espera máxima hasta 365 ms.
Las duraciones de `os2_exec` aparecen en múltiplos de unos 2 ms (1,93–1,97;
3,96; 5,96 ms); la causa no se verificó. Si estos valores justifican revisar
D-201 queda para el usuario («Precisiones tras S9»).

Pendientes para otras specs: TSC no invariante en A (se acepta con aviso);
PIT en C (si el chipset lo desactiva, HPET, decisión nueva); `gen_defer_drop`
lo usa S10 (D-209) para las fichas de un proceso terminado.

## Enmienda E1: granularidad histórica (D-215)

- Estado: implementada (26 de octubre de 2026). Va después del
  cierre de ST y antes de SK.
- Decisiones: D-190, D-191 (modificada), D-215.

### Cambios

1. **Una sola fuente del intervalo.** `os2_timer_interval` = 310 (décimas de
   ms) en `[limits]` de `servers.toml`, generado por `stubgen`; de ahí salen
   `QSV_TIMER_INTERVAL` (índice 22) y el período T de la cuadrícula
   (T = `os2_timer_interval` × 10^5 ns). Si la corrida larga fija
   T = 31,25 ms, la fuente pasa a ser el período en ns y
   `QSV_TIMER_INTERVAL` sigue en 310 (se pregunta antes de cambiarla).
2. **Cuadrícula** en una biblioteca de la personalidad (no de `kal42`):
   `tick_floor(now)` y `tick_deadline(now, ms)` = primer múltiplo de T
   estrictamente posterior a `now + ms × 10^6` (D-215), con prueba del host
   (bordes: `now + ms` exactamente sobre un tic, que da el tic siguiente;
   desborde de 32 bits de `ms`; módulo 2^32 de `QSV_MS_COUNT`). T = 31,0 ms
   (fijado el 26 de octubre de 2026).
3. **`DosSleep(n > 0)`:** el monitor calcula el plazo con `lib/clock` y la
   cuadrícula y llama a `time.wait_until`. La traducción debe seguir siendo
   declarativa en `api/doscalls.toml` (D-32): si el mapa no puede
   expresarla, detente y propón la ampliación de `stubgen`.
   `DosSleep(0)` sigue en `monitor.yield`.
4. **`QSV_MS_COUNT`:** `(tick_floor(clock_now()) / 10^6) mod 2^32`.
5. **Sonda `TIEMPO` ampliada** (enmienda de S0, grupo F): 320 pasos de
   `QSV_MS_COUNT` separados por `DosSleep(1)` con su suma y su media (además
   de la mediana y de los 20 primeros pasos); `DosSleep(n)` con n de 1 a
   40, con `dif` de cada uno. Reglas: la mediana se compara directamente con
   la referencia (se quita `desvio paso.mediana 1|2`); `minimo sleep*.dif`
   se conserva; `s6b_comprobar` exige en os2sel4 que cada `dif` sea múltiplo
   de T y estrictamente mayor que n (cota superior n + 2T solo como
   tolerancia de prueba, no contractual), que n = 31 tras despertar en un tic
   dé dos tics, y que la mediana de los pasos coincida con
   `QSV_TIMER_INTERVAL` / 10 ± 1 ms.
6. **Imagen `st`:** sin cambios; sigue verificando la resolución fina de
   `time` (D-215, punto 1).

### Requisitos

0. **E1-R0. Sonda ampliada** en `test/s0/tiempo/` y `S0.CMD F`. Avisa
   cuando esté en la carpeta compartida para correrla en ArcaOS. El período
   medio se revisa en la conversación y fija T antes de E1-R1 (hecho: T =
   31,0 ms, D-215).
1. **E1-R1. Fuente única del intervalo y cuadrícula** con sus pruebas del
   host.
2. **E1-R2. `DosSleep` y `QSV_MS_COUNT`** en el mapa, el monitor y el
   servidor OS/2.
3. **E1-R3. Cierre:** `ci.sh --run`; línea base encadenada
   `out/baseline-ST-E1` con su `comparacion-con-baseline-ST-R5.txt` (cambian
   en COM1 la sonda `TIEMPO` y `TIEMPOS`, y `q14` sigue variable); README,
   «Resultado de E1».

### Decisiones de implementación de E1

1. **Conversión reservada `monitor.tick_deadline` (usuario, E1-R2).** El mapa
   no podía expresar `DosSleep(n > 0)` → `time.wait_until`: un u32 solo llega
   a `duration` con `scale`. `stubgen` admite la clave `convert` en un
   parámetro de `api/`, con una tabla cerrada de conversiones (`CONVERSIONES`
   de `modelo.py`); hoy solo `monitor.tick_deadline`, de u32 a `instant`.
   Rechaza una conversión que no está en la tabla, tipos que no coinciden, la
   combinación con `scale`, `values`, `bits`, `range_error` o `from`, la falta
   de `to` y su uso en una API local; en `idl/core/` es una clave desconocida.
   No amplía los servicios neutrales: `time.wait_until` no cambia. El despacho
   generado llama una sola vez por solicitud, después de la regla `special`
   (`DosSleep(0)` sigue en `monitor.yield`) y antes de armar el mensaje, a
   `bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)`. El
   vencimiento no se recalcula ante reintentos ni respuestas diferidas. El
   monitor lo implementa con `tick_sleep_deadline` de `lib/os2tick`: una
   lectura de `clock_now`, la misma base que `time.wait_until` (D-190), y
   `tick_deadline`, que detecta el desborde (no satura). Si el reloj falla o
   el cálculo desborda, la función devuelve `false` y el despacho toma el
   camino de error interno de D-92 (`gen_internal_error`: `os2proc.exception`
   con `kind` = 5 y diagnóstico en COM2), nunca `now = 0`, que despertaría
   antes de tiempo en silencio, contra D-215. `kind` 5 es una falla de
   infraestructura que termina el proceso (D-90, D-92); cuando se implemente
   D-105 seguirá sin entregarse a la aplicación como excepción OS/2. Pruebas:
   generación y rechazos en `tools/stubgen/tests/test_st.py`, despacho en
   `test/host/test_doscalls.c` (conversión simulada, también su falla) y el
   cálculo con reloj simulado (falla del reloj, desborde y bordes de la
   cuadrícula) en `test/os2tick/`.

### Resultado de E1

Implementada el 26 de octubre de 2026 (7e8f154, 2262adb, db5546b, badd38d y
el cierre).

1. **Corrida larga de `TIEMPO` en ArcaOS** (E1-R0,
   `docs/investigacion/s0/2026-10-26/`): 320 pasos que suman 10 269 ms (media
   32,09, mediana 31); `DosSleep(n)` da 29–38 ms con n de 2 a 30 y 62–68 ms
   con n de 31 a 40; `QSV_TIMER_INTERVAL` = 310. Con ella el usuario fijó
   T = 31,0 ms y el contrato del primer tic estrictamente posterior (D-215).
2. **os2sel4, imagen `s6b` en B (corrida final):** los 320 pasos de
   `QSV_MS_COUNT` son de 31 ms (suma 9920, media 31,00, mediana 31, igual que
   la referencia); `DosSleep(n)` da 31 ms con n de 1 a 28, 62 ms con n de 29
   a 40 y 124 ms con 100; `DosSleep(50)` de `TIEMPOS` da 93 ms. Todas las
   diferencias son múltiplos de T, mayores que n y dentro de n + 2T, y
   `DosSleep(31)` da dos tics, como exige `s6b_comprobar.py`. A diferencia de
   ArcaOS, donde n ≤ 30 da un tic, en os2sel4 los últimos valores de n antes
   de 31 dan dos (desde 27 a 29 según la corrida): entre el despertar y la
   lectura siguiente la sonda escribe sus líneas por el COM1 serie, lo que
   corre `ahora` unos milisegundos después del tic; en ArcaOS la salida va a
   un archivo. Es coherente con el contrato de D-215, que no promete
   duraciones exactas.
3. **`QSV_MS_COUNT` en `s9p`:** `q14` = 806 y 868 en `SYSINFQ`, múltiplos de
   31; sigue como `excluir variable`.
4. **Imagen `st`:** sin cambios; `wait_for(10 ms)` de 10,08 a 10,09 ms en B y
   de 10,49 a 11,19 ms en A; `wait_until` de 72 a 89 µs después del plazo en
   B y de 1,10 a 1,17 ms en A.
5. `scripts/ci.sh --run`: `ci: OK` (test-host 34 s, build-A 93 s, build-B
   151 s, run-A 22 s, run-B 142 s).

Regresión: contra `out/baseline-ST-R5` (7ec37c3), 29 de los 30 archivos son
iguales; `B-s6b.com1.log` difiere solo en la sonda `TIEMPO` (38 casos nuevos
de `DosSleep(n)`, `paso suma` y `paso media_c` variables, y `paso mediana`
de 1 a 31), registrado en
`out/baseline-ST-E1/comparacion-con-baseline-ST-R5.txt` con el diff
completo. `TIEMPOS` no aparece: su diferencia pasó de unos 50 a 93 ms, pero
las dos corridas cumplen `minimo`. COM2 es igual en las 15 imágenes. La
corrida final es la nueva línea base encadenada, `out/baseline-ST-E1`
(badd38d).

