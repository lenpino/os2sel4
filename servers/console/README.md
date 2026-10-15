# Servidor de consola (S7)

Servidor nativo que escribe la salida de usuario en COM1 (Spec S7; D-36,
D-59 a D-66). Atiende el servicio `console` de `idl/console.toml` (id 6).

- **Puertos (D-61):** es el único que escribe en COM1 (0x3F8), con la cap de
  puertos E/S que le da `servers.toml` (`ioports`). El kernel y
  `seL4_DebugPutChar` de todas las tareas usan COM2 (0x2F8), por
  `console_port=0x2f8 debug_port=0x2f8` en la línea de comandos del kernel.
  En las pruebas, COM1 va a `com1.log` y COM2 a `serial.log`.
- **Arranque (D-65):** programa el UART con `uart_init` de `lib/uart/`
  (interrupciones desactivadas, 115200 baudios, 8N1, FIFO activada y vaciada,
  DTR y RTS), escribe `S7 consola` en COM1 y llama a `task.ready`.
- **`write(buf) → written` (D-62, D-63):** hasta 440 bytes
  (`gen_max_bytes()`), sin `fragment`: quien tenga más bytes los divide antes
  de llamar. Envía byte a byte sin traducción y espera LSR.THRE antes de cada
  uno. Un solo hilo atiende un mensaje a la vez, de modo que dos mensajes
  nunca se intercalan. `buf` vacío devuelve 0 sin tocar el UART. Si el UART
  falla, devuelve `ERROR_INVALID_FUNCTION` (1) y lo registra en COM2.
- **`query() → flags` (D-60, D-62):** propiedades neutras; bit 0 =
  dispositivo de caracteres, bit 1 = salida, bit 2 = entrada. En el MVP vale
  `0x3`. El servidor OS/2 las traduce a `DosQueryHType` en S6b.
- **Sin entrada (D-64):** la operación 3 queda reservada para la lectura.
- **Sin estado por PID (D-66):** la terminación de un proceso no avisa a la
  consola.

Los mensajes mal formados los rechaza con 87 el demultiplexor generado. Se
prueba con la imagen S7 (`scripts/build.sh A|B s7`, `scripts/test-s7.sh`):
ver `test/s7/`.
