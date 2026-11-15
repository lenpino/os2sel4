# Propuesta de IDL de R5 (Spec H6; primera detención de R5)

Propuesta del servicio neutral de sesión de texto, antes de implementar el
servidor. No cambia la IDL, el mapa ni el servidor: lo hace R5 cuando se
apruebe. Decisiones que aplica: D-63, D-128, D-200, D-220 a D-224, D-263,
D-266, D-271 y las decisiones 3 y 8 de la spec.

## 1. Servicio `text`, id 17

- **Nombre:** `text`, en `idl/core/text.toml`. Es neutral: no tiene tipos,
  estructuras ni códigos de OS/2 (A1). Lo atiende el servidor `console`,
  que lo agrega a su tabla de servicios junto con `console`, `io`,
  `objref`, `xfer` y `proclife`.
- **Id:** 17, el primero libre. Hoy se usan del 2 al 16, y el 1 está
  retirado (D-126).
- **Llamadores:** hilos OS/2 y procesos nativos. `servers.toml` ya da a
  `os2` el endpoint de `console`. `stats` rechaza a un hilo OS/2 con
  `ACCESS_DENIED`, igual que `console.stats` (decisión 42 de S8).
- **Sesión:** hay una sola sesión, así que ninguna operación lleva handle.
  La fachada comprueba `hvio` y `hkbd` y responde 436 o 439 sin hacer
  ninguna petición (fila «Contrato de las funciones» de «Lo observado en
  R1»).

| Id | Operación | Entradas | Salidas | Estados |
| --- | --- | --- | --- | --- |
| 1 | `tty` | `buf` (bytes, ventana) | — | `IO_ERROR` |
| 2 | `write_chars` | `row`, `col`, `buf` (bytes, ventana) | — | `INVALID_ROW`, `INVALID_COLUMN`, `IO_ERROR` |
| 3 | `write_cells` | `row`, `col`, `buf` (bytes, ventana) | — | `INVALID_ROW`, `INVALID_COLUMN`, `IO_ERROR` |
| 4 | `read_cells` | `row`, `col` | `buf` (bytes, ventana, cantidad `n`), `n` | `INVALID_ROW`, `INVALID_COLUMN` |
| 5 | `scroll_up` | `top`, `left`, `bottom`, `right`, `lines`, `cell` (bytes, 2, en el mensaje) | — | `INVALID_ROW`, `INVALID_COLUMN`, `IO_ERROR` |
| 6 | `cursor_get` | — | `row`, `col` | — |
| 7 | `cursor_set` | `row`, `col` | — | `INVALID_ROW`, `INVALID_COLUMN`, `IO_ERROR` |
| 8 | `ansi_get` | — | `on` | — |
| 9 | `ansi_set` | `on` | — | — |
| 10 | `mode` | — | `rows`, `cols` | — |
| 11 | `key_read` | `wait` | `present`, `char`, `scan`, `state`, `ext`, `ms` | `QUOTA_EXCEEDED`, `NOT_SUPPORTED` (solo hasta R6) |
| 12 | `key_peek` | — | las mismas de `key_read` | `NOT_SUPPORTED` (solo hasta R6) |
| 13 | `key_flush` | — | — | `NOT_SUPPORTED` (solo hasta R6) |
| 14 | `key_status` | — | `state` | `NOT_SUPPORTED` (solo hasta R6) |
| 15 | `stats` | — | `requests`, `com1_bytes`, `burst_max`, `busy_max_us`, `redraws` | `ACCESS_DENIED` |

Todos los escalares son `u32`. Todas las operaciones tienen respuesta y
declaran además `ACCESS_DENIED` para un llamador que no es un hilo OS/2 ni
un proceso nativo.

- **Teclado.** `key_read` lleva `deferred = true`. Con `wait` = 1 y la cola
  vacía, guarda al llamador en el banco de respuestas diferidas (D-200) y
  responde cuando llega una tecla, en orden de llegada. Con `wait` = 0 y la
  cola vacía responde enseguida con `present` = 0. `ext` vale 1 en una
  flecha o una tecla de función (`no_caracter` de `struct textses_tecla`).
  `ms` es la marca de tiempo en milisegundos, con `clock_ms_count` de
  `lib/clock`, que lee la página del reloj sin IPC. `state` es el estado de
  Mayúsculas de la decisión 3 de R4.
- **Banco de respuestas diferidas.** Propongo `deferred_slots = 64` para
  `console` en `servers.toml`. Con el banco lleno, `key_read` responde
  `QUOTA_EXCEEDED`. `proclife.exit` libera con `gen_defer_drop` las esperas
  del proceso que termina, como hace `time`.
- **Ventana y respuestas diferidas.** `key_read` no usa la ventana: sus
  salidas son escalares del mensaje. Por eso no entra en la prohibición de
  D-223 de diferir una operación con ventana, y `xfer.drain` sigue
  respondiendo `OK` sin hacer nada.
- **R5 y R6.** En R5 las cuatro operaciones de teclado responden
  `NOT_SUPPORTED`. R6 las implementa y quita ese estado de su lista.
- **`stats`.** Los contadores sirven para la prueba de una petición por
  llamada y para las mediciones en B (sección 5).

## 2. Ventana de transferencia y D-271 (1)

- **Por la ventana van** `buf` de `tty`, `write_chars` y `write_cells`
  (entradas) y `buf` de `read_cells` (salida, con su cantidad `n`). Cada
  uno declara `max = 16384`, el tamaño de la ventana (`window_bits` = 14,
  D-253). Hasta 440 bytes viajan en el mensaje y por encima de eso, en la
  ventana (D-224, 1). Ninguno lleva `fragment`, de modo que cada llamada es
  una sola petición. La excepción posible es `tty`, que es la decisión B.
- **En el mensaje van** las posiciones, el número de líneas, la celda de
  relleno de `scroll_up` (2 bytes) y todas las salidas escalares.
- **El servidor trabaja sobre la ventana** sin copiarla (D-271, 2). Pasa el
  puntero que da el demultiplexor a `textses_vio_*`, y `read_cells` escribe
  directamente en la ventana de salida.
- **Comprobación de D-271 (1).** El build comprueba con una constante
  derivada que la pantalla completa cabe en una ventana. En
  `servers/console/console.c` va
  `_Static_assert(TEXTSES_CELDAS * 2u <= GEN_WINDOW_BYTES, ...)`, con
  `TEXTSES_CELDAS` de `lib/textses/textses.h` y `GEN_WINDOW_BYTES` de
  `gen_cspace.h`, generado por `stubgen`. Hoy son 4000 y 16384 bytes. Una prueba de `stubgen`
  comprueba además que `max` de los cuatro `buf` es igual a
  `GEN_WINDOW_BYTES`.

## 3. `io.write` y el cambio de modo (decisión 3)

El servidor tiene un solo `struct textses`, estático, y una función de
emisión que manda una ráfaga a COM1 con `uart_putc`.

- **`io.write` en modo flujo:** valida la referencia como hoy. Envía los
  bytes a COM1 sin cambios (D-63) y los aplica al búfer con
  `textses_escribir`. Después llama a `textses_dibujar`, que en flujo no
  emite nada y solo olvida las regiones cambiadas. La salida de COM1 de las
  imágenes actuales no cambia.
- **`io.write` en modo pantalla:** aplica los bytes con `textses_escribir`
  y emite una sola ráfaga con `textses_dibujar`, solo con lo que cambió.
- **El cambio de modo** lo decide el núcleo: cada `textses_vio_*` que
  termina bien y cambia la pantalla o el cursor pasa la sesión a modo
  pantalla. Esa primera vez, `textses_dibujar` emite el prefijo
  `ESC[0m ESC[2J` y todas las celdas (decisión 8). Cada operación de
  `text` que escribe termina con una llamada a `textses_dibujar`, de modo
  que cada petición produce a lo sumo una ráfaga (D-271, 3).
- **Errores de COM1:** si `uart_putc` falla durante la ráfaga, la operación
  responde `IO_ERROR` (decisión 22 de S8). El búfer ya tiene el cambio
  aplicado, así que el redibujo siguiente lo vuelve a emitir.
- **`io.read`** sigue respondiendo `NOT_SUPPORTED`: `DosRead` del teclado
  no está en la etapa 1 (D-141).

## 4. Las catorce funciones de `TEXT32` (la fachada es R7)

| Función | Ordinal | Operación | Lo que hace la fachada (R7) |
| --- | --- | --- | --- |
| `VioGetMode` | 15 | `mode` | arma `VIOMODEINFO` desde `rows` y `cols` con la regla de `cb` de «Lo observado en R1» |
| `VioGetCurPos` | 12 | `cursor_get` | escribe las dos salidas |
| `VioSetCurPos` | 38 | `cursor_set` | `INVALID_ROW` → 358, `INVALID_COLUMN` → 359 |
| `VioWrtTTY` | 52 | `tty` | — |
| `VioWrtCharStr` | 47 | `write_chars` | 358 y 359 |
| `VioWrtCellStr` | 46 | `write_cells` | 358 y 359 |
| `VioReadCellStr` | 25 | `read_cells` | lee `*pcb` como longitud pedida y escribe `n` en `*pcb` |
| `VioScrollUp` | 34 | `scroll_up` | `pCell` de 2 bytes a `cell` |
| `VioGetAnsi` | 8 | `ansi_get` | — |
| `VioSetAnsi` | 36 | `ansi_set` | comprueba que `fAnsi` sea 0 o 1 |
| `KbdCharIn` | 60 | `key_read` | `Wait` 0 → `wait` = 1, `Wait` 1 → `wait` = 0, otro valor → 375; arma `KBDKEYINFO` |
| `KbdPeek` | 65 | `key_peek` | arma `KBDKEYINFO`; sin tecla escribe solo `fbStatus` = 0 |
| `KbdFlushBuffer` | 61 | `key_flush` | — |
| `KbdGetStatus` | 64 | `key_status` | arma `KBDINFO` con `cb` = 10 y las constantes observadas |

Firmas de 32 bits: `os2powerpc/bsesub.h`, líneas 207, 212, 222, 224, 506,
515, 522, 552, 583, 589, 593, 610, 613 y 629.

**Lo que se anticipa para R7, sin decidirlo ahora.** Varias entradas del
mapa piden cosas que `stubgen` hoy no expresa:

- armar una estructura de salida con varias salidas escalares y
  constantes (`VIOMODEINFO`, `KBDKEYINFO` y `KBDINFO`);
- la regla de `cb` de `VioGetMode`;
- un puntero de entrada y salida como longitud (`pcb` de
  `VioReadCellStr`);
- escribir solo `fbStatus` cuando no hay tecla.

Además, un `cb` mayor que 16384 da hoy `ERROR_INVALID_PARAMETER` en el
despacho. En OS/2 ese caso no está observado. Por la spec («Fachada»), R7
se detiene y propone la extensión de `stubgen`.

## 5. Una petición por llamada y mediciones en B (D-271, 1 y 7)

El servidor mantiene contadores de `text`:

- `requests`: peticiones recibidas, sin contar `stats`;
- `com1_bytes`: bytes emitidos a COM1 por `text` y por `io.write`;
- `burst_max`: la ráfaga más larga, en bytes;
- `busy_max_us`: el tiempo máximo entre recibir una petición y terminar su
  ráfaga, en µs, medido con `clock_now` de `lib/clock`;
- `redraws`: redibujos completos.

- **Prueba de R5 (imagen nueva `h6s`, en A y en B).** Un proceso nativo de
  prueba hace una secuencia conocida de N operaciones de `text` y lee
  `stats` antes y después.
  - Comprueba que `requests` aumentó exactamente en N.
  - Comprueba que una escritura que no cambia nada no agrega bytes a
    `com1_bytes`.
  - Comprueba que el cambio de una celda produce una ráfaga mínima, y que
    la secuencia de atributo solo aparece cuando el atributo cambia
    (D-271, 3).

  Una prueba de `stubgen` comprueba además que las entradas de `text` no
  llevan `fragment`.
- **Prueba de R7 y R8.** La misma comprobación de `requests` se repite
  desde `h6.exe`, que hace un número conocido de llamadas VIO. Así se
  verifica el camino del monitor. Al terminar el proceso, `proclife.exit`
  escribe en COM2 una línea
  `consola: texto peticiones=… com1=… rafaga_max=… ocupado_max_us=… redibujos=…`,
  y el comprobador compara `peticiones` con el número de llamadas.
- **Mediciones en B.** La imagen `h6s` corre en Fusion. La secuencia
  incluye un redibujo completo, una escritura TTY de 80 caracteres, un
  desplazamiento y un cambio de una celda.
  - Para cada operación se toman de `stats` los bytes de COM1 y el tiempo
    de ocupación.
  - El redibujo completo da `busy_max_us`. Para comparar: unos 4000 bytes
    más las secuencias son del orden de 347 ms a 115 200 baudios (D-271,
    7).
  - Los valores se informan en la detención de R5. La carga simultánea con
    recepción es de R6.

## Decisiones pedidas

- **A. Estados de fila y columna.** VIO distingue 358 (fila) de 359
  (columna), y `idl/core/status.toml` no tiene dos estados neutros que los
  separen.
  - Propongo agregar `INVALID_ROW` = 16 e `INVALID_COLUMN` = 17, como
    precisión de D-128 con sus traducciones por omisión en
    `api/errors.toml`.
  - La alternativa es reusar `INVALID_ARGUMENT` para la fila e
    `INVALID_REQUEST` para la columna, pero sus nombres no dicen eso.
  - **Recomiendo los estados nuevos.**
- **B. `tty` con más de 16 KB.** `VioWrtTTY` acepta `cb` de 32 bits.
  - Con `fragment`, como `io.write`, una cadena de más de 16 KB va en
    varias peticiones, y las cadenas de hasta 16 KB siguen siendo una
    petición. El precio es una salida `written` que la fachada no usa.
  - Sin `fragment`, más de 16 KB da `ERROR_INVALID_PARAMETER`, que es un
    comportamiento no observado en OS/2.
  - **Recomiendo `fragment`.** `DosWrite` al handle 1 ya trocea la misma
    salida de ese modo, y D-271 (1) se cumple en todo lo que cabe en la
    ventana.
- **C. `console.write` en modo pantalla.** Lo usan los servidores y los
  procesos nativos.
  - Propongo que siga yendo a COM1 sin pasar por el búfer, como camino de
    diagnóstico.
  - Pasarlo por el búfer haría que un proceso nativo cambiara la pantalla
    de la sesión OS/2.
  - **Recomiendo dejarlo directo.**
