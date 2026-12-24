# Imagen interactiva h8i (solo B)

Consola interactiva de H8 (Spec H8, R5; D-311, D-315). `ECO.EXE`
(`guest/eco/`) muestra texto en la pantalla de la máquina y recibe el
teclado de la máquina, sin COM1.

- **Servidores:** los de producción, como en `h6`. `console` dibuja en VGA
  (`device_memory` y el CRTC) y lee el teclado PS/2 por el 8042 y la IRQ 1,
  su única interrupción. No tiene COM1: no se programa el UART, no hay
  saludo, no hay drenaje.
- **Opciones de `console`** (`CMakeLists.txt`):
  - `CONSOLA_PS2` y `CONSOLA_SIN_COM1`;
  - `CONSOLA_REGISTRO_TECLAS`, que escribe en COM2 cada tecla que entrega
    `key_read` («consola tecla …»), y después los contadores del backend
    PS/2 («consola ps2 …»), las mediciones de VGA («consola med vga …») y
    las llamadas a `console.write` («consola vga console_write …»).
- **`startup`:** `ECO.EXE` una vez.

`scripts/build.sh B h8i` arma la imagen, con `out/guest/ECO.EXE` de
`scripts/guest.sh`. `scripts/test-h8i.sh B` corre la fase automática, sin
ventana, y forma parte de `run-B` de `scripts/ci.sh`. `scripts/test-h8i.sh B
--manual` abre la ventana de la VM y agrega la demostración manual. Los pasos
son:

1. Abre la ventana de la VM con el servidor VNC de la VM en
   `127.0.0.1:5971` y comprueba que no escucha en otra dirección.
2. Envía por VNC las teclas de `scripts/h8t_qemu.py`, salvo Esc, y comprueba
   cada una por COM2 contra los valores esperados: los de ArcaOS de R1,
   D-316 y H6. Guarda capturas antes y después.

   Since d2 of H10d, Ctrl+c is not sent either: os2 takes it as a signal,
   which ends `ECO.EXE`, as D-316 foresaw (Spec H10, «Expectations that
   change in d2»; `scripts/h8i_vnc.py`). `h8t`, native, still sends it.
3. Solo con `--manual`: espera la fase manual, hasta que exista
   `out/B-h8i/fin`.
4. Si `ECO.EXE` no terminó, envía Esc por VNC. Después apaga la VM y
   resume con `scripts/h8i_comprobar.py`.

## Lista de comprobación de la fase manual

Haga clic dentro de la ventana de la VM para que capture el teclado. Pulse
cada paso una vez, con un segundo de pausa, y mire la pantalla de la VM.

| Paso | Qué hacer | Qué debe verse en la pantalla |
| --- | --- | --- |
| 1 | Escriba `hola` | `hola` |
| 2 | Intro | Una línea nueva |
| 3 | Escriba `abc` y pulse Retroceso | `ab` (la `c` borrada) |
| 4 | Flecha arriba (↑) | `<E0:48>` |
| 5 | F5 (con fn si hace falta) | `<00:3F>` |
| 6 | Mayúsculas+a | `A` |
| 7 | Ctrl+a | `<01:1E>` |
| 8 | Inicio (fn+←) | `<E0:47>` |
| 9 | Escriba `x` | `x` |
| 10 | Mueva el ratón dentro de la ventana durante unos 5 segundos, sin hacer clic ni pulsar teclas | Nada nuevo |
| 11 | Escriba `m` | `m`, justo después de la `x` |
| 12 | Esc | `ECO.EXE` termina; la pantalla queda como está |

Al terminar, en una terminal del Mac: `touch out/B-h8i/fin`.

El paso 10 es la comprobación del puerto auxiliar: en B está habilitado
(byte de comando 0x47, R1). `h8i_comprobar.py` busca el par «x» y «m»: entre
los dos, el contador de bytes auxiliares descartados debe subir, y no debe
aparecer ninguna tecla. También registra las interrupciones sin dato.
