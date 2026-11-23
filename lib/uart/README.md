Programación y escritura por sondeo del UART 16550: secuencia de arranque de D-65 y espera de LSR.THRE de D-63 (S7).

Interfaz neutra en `uart.h` (Spec SP, R5; D-182): `struct uart_dev { cap, base }`, que construye el componente con la cap y la base de su configuración (la consola y el eco de S3: `GEN_SLOT_IOPORT` y `UART_COM1`); solo `arch/` interpreta los campos. `uart_init(dev)` y `uart_putc(dev, c)` solo envuelven invocaciones de seL4 y devuelven `seL4_Error` (precisión de D-182), de modo que la consola conserva el número de error en «consola: error de seL4 N en X».

Backend x86_64 en `arch/x86_64/uart.c`: puertos de E/S con la cap de `ioports` de `servers.toml` (D-136); `base` es el primer puerto del UART. CMake elige `arch/${KernelSel4Arch}`.

Recepción (Spec H6, R6; D-271, 6):
- `uart_rx.h` y `uart_rx.c` tienen la función única de drenaje,
  `uart_rx_drenar`. Es C neutro, sin seL4, y lee los registros por una
  función que le pasa el llamador.
  - Vacía el FIFO hasta 64 bytes por llamada y cuenta los desbordes, los
    errores de línea, los drenajes que encuentran el FIFO vacío y las
    lecturas que fallan.
  - Devuelve el último LSR, para que la espera del transmisor vea THRE en
    la misma lectura.
  - `uart_tx_esperar` es la espera de LSR.THRE con límite, que drena el
    FIFO mientras espera. Recibe el reloj como función, y el límite se
    cumple haga lo que haga el reloj (BUG-009): una lectura fallida termina
    la espera con `UART_TX_FALLA_RELOJ`, y el instante 0 es un inicio
    válido.
  - Pruebas del host en `test/uart/`.
- `uart_leer`, `uart_escribir_thr` y `uart_rx_activar` (IER y OUT2) son las
  primitivas de `arch/` que usa la consola.
- `uart_putc` espera LSR.THRE sin límite. Solo la usa la prueba S3
  (`test/s3/s3echo_con.c`). La consola no la usa: espera THRE con
  `uart_tx_esperar` y su límite de 10 ms por byte, y responde `IO_ERROR`
  al superarlo o si el reloj falla (D-271, 6).
