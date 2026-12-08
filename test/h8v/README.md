# Imagen de texto VGA (A)

Prueba del backend de texto VGA de `console` (Spec H8, R3; D-308, D-312, 2).
Es la imagen `h6s` con un cambio en `console`: `servers.toml` le da la
memoria de dispositivo del búfer de texto (`device_memory = [[0xB8000,
0xBFFFF]]`) y los puertos del CRTC (0x3D4 y 0x3D5, segundo rango de
`ioports`), y con eso dibuja en VGA y no por COM1 (D-311). COM1 sigue como
entrada del terminal (IRQ 4). `scripts/build.sh A h8v` arma la imagen y
`scripts/test-h8v.sh A` la corre.

`h8vtest` es la personalidad, como `h6stest`: crea el proceso nativo
`h8vnat`, le instala el handle 1 sobre el objeto consola y espera la falta
con la que termina. `h8vnat` hace los casos. Después de cada uno escribe
«H8V caso <n> <nombre> listo» en COM2 y espera una tecla por COM1.

Mientras tanto, `scripts/h8v_qemu.py` detiene el invitado y lee desde QEMU
la memoria real del dispositivo en 0xB8000 («pmemsave») y los registros
0x0E y 0x0F del CRTC (monitor humano). Los compara con la pantalla que
calcula por su cuenta: cada carácter, cada atributo y el cursor. No usa
`read_cells`. Después reanuda el invitado y envía la tecla «g».

| Caso | Operaciones |
| --- | --- |
| 1 `celdas` | `write_cells` de toda la pantalla, carácter 0x20 + (7i mod 95) y atributo (13i + 5) mod 256, con el bit 7; cursor en (12, 34). |
| 2 `una_celda` | `write_cells` de «Z» con 0x4E en (24, 79); cursor en (0, 0). |
| 3 `sin_cambio` | Lo mismo otra vez: no cambia ninguna celda ni el cursor. |
| 4 `caracteres` | `write_chars` de «HOLA» en (5, 10): los atributos no cambian. |
| 5 `desplazamiento` | `scroll_up` de toda la pantalla una línea, con la fila nueva en « » y 0x1F. |
| 6 `tty` | Cursor en (20, 0) y `tty` de «abc», CR, LF y «xyz» con el atributo de ANSI (0x07); el cursor queda en (21, 3). |
| 7 `io_write` | `io.write` de «io» por el handle 1; el cursor queda en (21, 5). |
| 8 `peor_caso` | El peor caso de D-271 (7): «A» + i mod 26 con 0xFF y 0xFE alternados; cursor en (24, 79). |

Antes y después de cada caso, `h8vnat` llama a `text.stats`, y `console`
escribe en COM2 las mediciones del intervalo. La línea que sigue a «H8V med
caso <n> <nombre>» es la del caso.

La prueba exige también que COM1 no reciba ningún byte de la imagen después
de los del firmware (SeaBIOS e iPXE, hasta «Booting from ROM..»). La
evidencia queda en `out/corridas/h8r3/<fecha y hora>-A/`.
