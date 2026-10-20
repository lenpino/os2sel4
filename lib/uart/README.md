Programación y escritura por sondeo del UART 16550: secuencia de arranque de D-65 y espera de LSR.THRE de D-63 (S7).

Interfaz neutra en `uart.h` (Spec SP, R5; D-182): `struct uart_dev { cap, base }`, que construye el componente con la cap y la base de su configuración (la consola y el eco de S3: `GEN_SLOT_IOPORT` y `UART_COM1`); solo `arch/` interpreta los campos. `uart_init(dev)` y `uart_putc(dev, c)` solo envuelven invocaciones de seL4 y devuelven `seL4_Error` (precisión de D-182), de modo que la consola conserva el número de error en «consola: error de seL4 N en X».

Backend x86_64 en `arch/x86_64/uart.c`: puertos de E/S con la cap de `ioports` de `servers.toml` (D-136); `base` es el primer puerto del UART. CMake elige `arch/${KernelSel4Arch}`.
