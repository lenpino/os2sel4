# Servidor de consola (S7; enmienda S8)

Servidor nativo que escribe la salida de usuario en COM1 y es dueño del
objeto consola (Spec S7 y S8; D-36, D-59 a D-66, D-122, D-125). Atiende
`console` (`idl/core/console.toml`, id 6), el protocolo `io` (id 9) sobre el
objeto consola y `objref` (id 10), con un solo hilo. Desde S11 atiende
también `xfer` (id 16) y `proclife`, porque tiene ventana de transferencia
(`window = true` en `servers.toml`).

- **Puertos (D-61):** es el único que escribe en COM1 (0x3F8), con la cap de
  puertos E/S que le da `servers.toml` (`ioports`). El kernel y
  `seL4_DebugPutChar` de todas las tareas usan COM2 (0x2F8), por
  `console_port=0x2f8 debug_port=0x2f8` en la línea de comandos del kernel.
  En las pruebas, COM1 va a `com1.log` y COM2 a `serial.log`.
- **Arranque (D-65):** programa el UART con `uart_init` de `lib/uart/`
  sobre un `struct uart_dev` con `GEN_SLOT_IOPORT` y `UART_COM1` (interfaz
  neutra, backend x86_64 en `lib/uart/arch/x86_64/`; Spec SP, R5)
  (interrupciones desactivadas, 115200 baudios, 8N1, FIFO activada y vaciada,
  DTR y RTS), escribe `S7 consola` en COM1 y llama a `task.ready`.
- **Escritura (D-62, D-63):** hasta 440 bytes por mensaje
  (`gen_max_bytes()`); envía byte a byte sin traducción y espera LSR.THRE
  antes de cada uno. Un solo hilo atiende un mensaje a la vez, de modo que dos
  mensajes nunca se intercalan. Si el UART falla, `IO_ERROR` (decisión 22 de
  S8) y lo registra en COM2 con «consola: ».
- **Ventana (Spec S11; D-220 a D-224, D-253):** `io.write` acepta hasta
  16 KB por petición por la ventana de transferencia del hilo que llama.
  Memoria la mapea en `GEN_WINDOW_SERVER(pid, k)`, y el demultiplexor
  generado la deduce solo del badge (D-222). Las escrituras más largas
  llegan en varios trozos, y cada trozo es una petición; un mensaje sigue
  sin intercalarse con otro, pero una escritura de varios trozos sí puede
  intercalarse con la de otro hilo (D-224, 4). `console.write` no usa la
  ventana.
- **`xfer.drain` and `proclife.exit` (D-223; Spec H10, H10c):** since
  H10c, `io.read` and `text.key_read` can wait with a deferred reply.
  `xfer.drain` cancels, without a reply, the waiting reads of the thread
  that ends, and `proclife.exit` those of every thread of the process; both
  answer `OK` after that, so no operation of the caller uses its window
  any more. A line being edited for a cancelled read is dropped (D-347, 7).
  The console is in `exit_order` 3, before memory, which removes the
  windows.
- **`console` (servidores y procesos nativos):** `write(buf) → written`,
  `query() → flags` (bit 0 caracteres, bit 1 salida, bit 2 entrada; `0x7`,
  D-60, with the input bit since the maintenance after H10c, I-12) y `stats() → refs`. Un hilo OS/2 tiene endpoint a la consola para
  `io`, pero `console` le responde `ACCESS_DENIED` (decisión 42 de S8).
- **`objref` (solo `objects`, D-122):** `add` registra la referencia con
  `lib/objref/` (256 como máximo; al agotarse, `QUOTA_EXCEEDED`); `obj`
  distinto de 1 da `NOT_FOUND`. Rights other than `READ`, `WRITE` and
  `QUERY` give `ACCESS_DENIED` (`READ` since H10c). `drop` y `drop_all` la
  retiran.
- **`io` (D-122, D-125):** valida la referencia por (índice del PID del badge,
  índice del handle) y generación, después la operación y después el derecho
  (orden de `idl/core/io.toml`). `write` (`WRITE`) escribe como `console.write`;
  `flush` (`WRITE`) responde `OK`; `seek` responde `NOT_SUPPORTED`; `query`
  (`QUERY`) da `class` = 2 y los `flags` de D-60.
- **Input:** `io.read` reads lines of the console since H10c (see «Line
  input» below). Operation 3 of `console` stays reserved (D-64): servers
  and native processes read with `io.read` too.
- **Sesión de texto (Spec H6, R5; D-263, D-271):** atiende el servicio
  `text` (`idl/core/text.toml`, id 18) sobre una sesión de `lib/textses`, con
  `deferred_slots` = `max_tasks` × `max_threads` para `key_read`.
  - **`io.write`:** en modo flujo envía los bytes a COM1 sin cambios y además
    los aplica al búfer. Desde la primera llamada de VIO que cambia la
    pantalla o el cursor (decisión 3), cada petición de `text` o de
    `io.write` termina con a lo sumo una ráfaga dibujada desde el búfer, solo
    con lo que cambió (D-271, 3).
  - **`console.write`** sigue yendo directo a COM1, como camino de
    diagnóstico. En modo pantalla, lo siguiente que se dibuja es un redibujo
    completo (decisión C de la IDL de R5).
  - **Ventana:** los datos de las celdas se procesan en la ventana de
    transferencia, sin copia intermedia (D-271, 2). Un `_Static_assert`
    comprueba que la pantalla completa cabe en una ventana (D-271, 1).
  - **Contadores:** `text.stats` (solo servidores y procesos nativos) da las
    peticiones, los bytes de COM1 (en la imagen VGA, los del backend VGA; ver
    «Salida VGA por imagen»), la ráfaga máxima, el tiempo máximo de
    ocupación en µs (con `lib/clock`) y los redibujos completos (D-271, 7).
    La ocupación de una petición de `text` o de `io.write` va desde que se
    recibe hasta después de la respuesta (`srv_after_reply`), con las
    operaciones de teclado y las respuestas a los hilos en espera
    incluidas (BUG-012; `textses_ocupado_*` de `lib/textses`).
  - **Teclado (R6; D-64, D-266, D-271, 5 y 6):** con `irq = { ioapic = 0,
    pin = 4 }` en `servers.toml`, el servidor activa la interrupción de
    recepción del UART (IER y OUT2). La IRQ 4 drena el FIFO, lo confirma y
    vuelve a drenar, y los bytes van al traductor y a la cola de
    `lib/textses`. Una IRQ que encuentra el FIFO vacío se confirma sin error
    y se cuenta.
    - `key_read` con la cola vacía y `how` = 1 guarda al llamador (D-200).
      Los hilos que esperan se responden en el orden en que llegaron, cuando
      llega una tecla, sin sondeo. `proclife.exit` suelta las esperas del
      proceso. Desde R7, `how` = 2 devuelve la tecla sin retirarla, como
      `key_peek` (`IO_PEEK` de `KbdCharIn`); otro valor que no sea 0, 1 o 2
      da `INVALID_ARGUMENT`.
    - Desde R7, `key_read` y `key_peek` dan también `unicode`, el punto de
      código de la tecla (0 en una flecha o una tecla de función), y
      `text.mode` da `buf_bytes`, filas × columnas × 2.
    - Las imágenes sin `irq` en `console` no activan la recepción.
  - **Un solo camino de recepción (D-271, 6):** la IRQ 4 y la espera del
    transmisor usan la misma función, `uart_rx_drenar` de
    `lib/uart/uart_rx.c`, con la misma cola y los mismos contadores.
    - La espera de LSR.THRE antes de cada byte drena el FIFO y tiene un
      límite de 10 ms (`ESPERA_TX_MAX_NS`), con `uart_tx_esperar` de
      `lib/uart`. Al superarlo, la operación responde `IO_ERROR` y registra
      «consola: espera del transmisor agotada en <operación> us=<n>», con los
      µs medidos entre la primera y la última lectura del reloj de esa espera
      (incidencia I-2 de `docs/incidencias.md`, abierta). Si el reloj falla
      durante la espera, responde `IO_ERROR` y registra «consola: reloj
      fallido en la espera del transmisor en …»: el límite se cumple aunque
      el reloj no responda (BUG-009).
    - `text.key_stats` (solo servidores y procesos nativos) da los bytes
      recibidos, los desbordes, los errores de línea, las teclas perdidas
      por cola llena, las secuencias descartadas, las IRQ con el FIFO vacío
      y las esperas agotadas.
  - Se prueba con la imagen `h6s` (`test/h6s/`).

**Contratos y enrutador (Spec H8, R2; D-306, D-307):** el dibujo y la
entrada pasan por los contratos y el enrutador mínimo de `lib/consola`. El
comportamiento es el de antes en todas las imágenes:

- **Backend serie** (`serie.c`, `serie_salida`): es el código del UART que
  estaba en `console.c`, movido sin cambios. `directo` envía los bytes a
  COM1 con la espera acotada de LSR.THRE y llama a `textses_desalinear`.
  En modo flujo esa llamada no hace nada, y en modo pantalla hace que el
  siguiente dibujo sea un redibujo completo, como antes en
  `console.write`. `dibujar` dibuja con `textses_dibujar` y, si el UART
  falla, desalinea. Los bytes de la recepción van al traductor de la sesión
  activa por `consola_entrada_terminal`.
- **`console.c`** llama a `consola_directo` en el saludo, en
  `console.write` y en `io.write` en modo flujo, y a `consola_dibujar` al
  final de cada petición. Los contadores de `text.stats` y de
  `text.key_stats` no cambian de significado.
- Las peticiones de `text` trabajan sobre la sesión del llamador (hoy la
  única). La IRQ 4 y su confirmación siguen en `console.c`.
- La selección de backends por imagen (D-311) y los backends VGA y PS/2 son
  de R3 a R5.

**Salida VGA por imagen (Spec H8, R3; D-308, D-311):** una imagen cuyo
`servers.toml` da a `console` memoria de dispositivo (`device_memory`) dibuja
con el backend de texto VGA (`arch/x86_64/vga.c`) y no por COM1. Las demás
imágenes dibujan por COM1, como antes. La imagen que lo usa agrega el fuente
con `target_sources(console PRIVATE ${CONSOLA_VGA})`; hoy es solo `h8v`
(`test/h8v/`).

- **Backend VGA:** la sombra y el cálculo de diferencias son de
  `lib/consola/celdas.c`. Escribe en `KAL42_DEVMEM_BASE` solo las celdas que
  cambiaron, con el atributo tal cual, y la posición del cursor en los
  índices 0x0E y 0x0F del CRTC (0x3D4 y 0x3D5, el rango de `ioports` que
  empieza en 0x3D4, `GEN_SLOT_IOPORT_CONSOLE_3D4`) solo cuando se movió. Los valores están en `docs/fuentes.md`,
  fila «Registros VGA del modo de texto». No cambia el modo, la forma del
  cursor ni la dirección de inicio. Si falla un puerto del CRTC, escribe
  «consola: vga: puertos del CRTC fallidos en <operación>» y la operación
  responde `IO_ERROR`.
- **`io.write`:** con VGA va siempre al búfer y se dibuja, también en modo
  flujo, porque la pantalla muestra la sesión. `console.write` se acepta y
  no se dibuja (`directo` del backend VGA no hace nada).
- **Contadores** (pendiente 9 del cierre de H8): en la imagen VGA, los
  nombres de `text.stats` no describen lo que cuentan, porque la IDL no
  cambió:
  - `com1` y `rafaga_max` cuentan bytes del backend VGA, no de COM1: dos por
    celda escrita en la memoria del dispositivo, sin los puertos del cursor;
  - `redibujos` cuenta los dibujos que escribieron las 2000 celdas.

  En las demás imágenes siguen contando los bytes de COM1 y los redibujos
  completos del terminal. Un programa que lea `text.stats` debe saber qué
  backend de salida tiene su imagen.
- **Mediciones de R3** (spec, «Lo que fija R2 para R3»): cada petición que
  dibuja se mide con `lib/clock`. Se miden la actualización de `lib/textses`,
  desde la recepción hasta el dibujo, el dibujo del backend VGA y las celdas
  escritas. Cada llamada a `text.stats` escribe en COM2 el máximo y el total
  desde la llamada anterior: «consola med vga peticiones=<n>
  textses_ns_max=… textses_ns_total=… vga_ns_max=… vga_ns_total=…
  celdas_max=… celdas_total=…».
- La entrada del terminal de COM1 (IRQ 4) sigue igual.

**Teclado PS/2 por imagen (Spec H8, R4; D-309, D-311):** una imagen que se
compila con `CONSOLA_PS2` y le da a `console` los puertos 0x60 y 0x64 (dos
rangos de `ioports`, `GEN_SLOT_IOPORT_CONSOLE_60` y `GEN_SLOT_IOPORT_CONSOLE_64`)
y la IRQ 1 (`irq = { ioapic = 0, pin = 1 }`) lee
el teclado con el backend i8042 (`arch/x86_64/i8042.c`) y no activa la
recepción de COM1. Hoy es solo `h8t` (`test/h8t/`).

- **IRQ 1 en el bucle de `console`:** drena el controlador mientras el bit 0
  del estado está en 1, confirma la interrupción y vuelve a drenar, como la
  IRQ 4. Una interrupción sin dato se tolera y se cuenta. Al arrancar drena
  una vez, porque un byte que quedó del arranque retendría la siguiente
  interrupción. No envía comandos al controlador ni al teclado.
- **Puerto auxiliar:** los bytes con el bit 5 del estado se descartan y se
  cuentan, sin comandos a ese puerto.
- **Eventos:** el traductor de set 1 (`lib/consola/arch/x86_64/set1.c`)
  entrega cada tecla de la lista cerrada a `consola_entrada_tecla`, que la
  pone en la cola de la sesión con `textses_tecla_poner`: la misma cola y
  las mismas reglas que COM1 (D-309, 3).
- **Contadores:** `text.key_stats` da los bytes del teclado, las
  interrupciones sin dato y las teclas descartadas en `rx_bytes`,
  `irq_empty` y `seq_dropped`. Cada llamada escribe en COM2 todos los
  contadores del backend: «consola ps2 bytes=… aux=… descartadas=… vacias=…
  fallas=… perdidas=…».

**Imagen interactiva (Spec H8, R5; D-311):** tres opciones de compilación
que hoy usa solo `h8i` (`test/h8i/`):

- **`CONSOLA_SIN_COM1`:** la imagen no le da COM1 a `console`. No se
  programa el UART, no se escribe el saludo «S7 consola» y no se drena el
  FIFO al final de cada petición.
- **Rangos de `ioports` por nombre** (mantenimiento posterior a H8,
  pendiente 5): `stubgen` genera `GEN_SLOT_IOPORT_<SERVIDOR>_<PRIMER
  PUERTO>` para cada rango, y `vga.c` e `i8042.c` usan esos nombres. El
  orden de los rangos en `servers.toml` no importa, y una imagen que no le
  da a `console` el rango que un backend necesita no compila.
- **`CONSOLA_REGISTRO_TECLAS`:** cada tecla que entrega `key_read` se
  escribe en COM2, con sus salidas («consola tecla caracter=… unicode=…
  scan=… estado=… ext=…»). Después van los contadores del backend PS/2, las
  mediciones de VGA desde la tecla anterior y las llamadas a `console.write`.
  Los mismos contadores se escriben cuando termina un proceso
  (`proclife.exit`).

**`console.write` con VGA** (spec, «Lo que fija R3 para R4 a R6»): el
backend VGA no lo dibuja. Se cuentan las llamadas y los bytes, y la cuenta
se publica en COM2 con los demás contadores («consola vga console_write
llamadas=… bytes=…»). No se pierde en silencio.

**Deuda (decisión 2 de la revisión de R5 de H8):** contar no es entregar la
salida. En la configuración VGA, `console.write` no tiene un destino
visible: sus bytes no se dibujan ni se copian a COM2, solo se cuentan. No se
agrega otro backend ni se usa `seL4_DebugPutChar` para eso. Las aplicaciones
OS/2 escriben con `io.write`, que sí se dibuja.

**Registro de `text` (Spec H6b, R6):** compilada con `OS2_TEXT_REGISTRO`,
solo en la imagen `h6ba` (`test/h6ba/README.md`), la consola escribe en COM2
cada petición de `text` al recibirla: `consola: text <op> pid=<p> tid=<t>` y
sus entradas, con los bytes como `n=`, `suma=` y `texto=`. Es instrumentación
pura: no cambia las respuestas, los estados ni el orden de procesamiento.

Los mensajes mal formados los rechaza el demultiplexor generado con
`INVALID_ARGUMENT`. Se compila con `GEN_CHECK_STATUS`. Se prueba con las
imágenes S7 (`console` desde procesos nativos) y S8 (`io` y `objref`), y con
los casos 10 a 15 de S4 en B.

**Line input (Spec H10, H10c; D-347):** `io.read` (`READ`) on the console
object reads one line, with the neutral engine and the delivery rules of
`lib/consola` (`line.c` and `reads.c`; `lib/consola/README.md`).

- **Limit:** `LIMITE_IO_READ` is 437 data bytes, so that the line and its
  CR LF fit in one message (`_Static_assert` against `GEN_MAX_BYTES`). It is
  a provisional value of os2sel4 (D-347, 2; Spec H10, «Provisional rules of
  H10c»), not a documented limit of OS/2. At the limit, other characters
  are ignored; Backspace, Esc and Enter still work.
- **Wait (D-347, 4; D-223):** `io.read` is in `defers` of `servers.toml`. A
  read without a finished line waits with a deferred reply; the keys go to
  the line of the first waiting read and are echoed as the engine says. The
  echo uses the output of the image: in stream mode on COM1 (counted as
  `io.write`), otherwise into the session and drawn.
- **Delivery (D-347, 5):** each read gets at most its buffer; the rest of a
  finished line stays for the next read of any thread. A read of 0 bytes
  waits for a line and leaves it whole. A continuation chunk of a long read
  (`chunk_off` other than 0) never waits: it gets what is left, possibly 0
  bytes.
- **Arbitration (D-347, 6; provisional):** `io.read` and `text.key_read`
  with wait share one queue in arrival order. A key read waits behind a line
  read and gets the next key after that line; a read without wait gets
  nothing while a read waits.
- **Ownership (D-347, 7; provisional):** the line belongs to the console
  session, not to a process. The end of a thread or of a process cancels
  only its own reads (see `xfer.drain` above); a finished line partly read
  stays for the next reader.
- **Ctrl+C:** with `os2` subscribed (`text.break_subscribe`), Ctrl+C is a
  signal (D-348): console counts it and notifies `os2`, and the key does not
  enter the queue. Without a subscriber, console delivers the key 0x03, which
  enters the line as `^C` (D-347, 8). D-310 ended in the OS/2 sessions when
  H10d closed (24 December 2026).
- **Bank:** `GEN_DEFERRED_SLOTS_CONSOLE` operations wait at most. When the
  bank is full, `io.read` answers `IO_ERROR` and writes «consola: aviso: banco
  de lecturas lleno» on COM2; `text.key_read` keeps `QUOTA_EXCEEDED`.
