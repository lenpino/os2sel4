# Imagen de la sesión de texto (A y B)

Prueba del servicio `text` del servidor `console` (Spec H6, R5; D-263,
D-271; decisiones 3 y 8 de la spec y decisiones A a C de la IDL de R5). Usa
los servidores de producción, `h6stest` como personalidad y su proceso
nativo `h6snat`. `scripts/build.sh <config> h6s` arma la imagen y
`scripts/test-h6s.sh A|B` la corre.

`h6stest` crea el espacio y la ventana de `h6snat` antes de que exista su
hilo, como `s11ntest`. Instala el handle 1 sobre el objeto consola para
probar `io.write` y espera la falta en `H6S_DIR_FALLO` con la que termina el
proceso. `h6snat` lee `text.stats` antes y después de cada paso: peticiones,
bytes de COM1, ráfaga máxima, tiempo máximo de ocupación y redibujos.

| Caso | Qué se comprueba |
| --- | --- |
| 1 `flujo` | `io.write` en modo flujo envía a COM1 exactamente sus bytes y además los aplica al búfer. No cuenta como petición de `text` ni redibuja. |
| 2 `consultas` | `mode`, `cursor_get` y `ansi_get` son una petición cada una, no emiten nada y no cambian el modo. `mode` da 25 filas, 80 columnas y 4000 bytes de búfer (R7). |
| 3 `redibujo` | El primer `cursor_set` pasa a modo pantalla con un redibujo completo de al menos 2000 bytes. |
| 4 `una_peticion` | Doce llamadas dan exactamente doce peticiones (D-271, 1), incluidas las de teclado, que responden `NOT_SUPPORTED` hasta R6. |
| 5 `sin_cambio` | Reescribir el mismo contenido no emite nada (D-271, 3). |
| 6 `una_celda` | Cambiar una celda emite una ráfaga corta, de 24 bytes como máximo. |
| 7 `tty_largo` | Una `tty` de 16 387 bytes va en dos trozos. Una secuencia ANSI cortada en el borde de la ventana se completa con el segundo trozo (decisión B). |
| 8 `io_pantalla` | En modo pantalla, `io.write` pasa por el búfer y se dibuja. |
| 9 `errores` | Fila o columna fuera de rango dan `INVALID_ROW` e `INVALID_COLUMN` y no emiten nada (decisión A). |
| 10 `diagnostico` | `console.write` va directo a COM1, y lo siguiente que se dibuja es un redibujo completo (decisión C). |
| 11 `teclado` | Sin teclas, `key_read` sin espera, `key_peek`, `key_read` con `how` = 2 (R7), `key_flush` y `key_status` responden enseguida y sin nada (R6). `how` = 3 da `INVALID_ARGUMENT`. |
| 12 `peor_caso` | Peor caso de D-271 (7): cada celda tiene un atributo distinto del de sus vecinas (0xFF y 0xFE alternados), así que cada una lleva su secuencia de atributo. Se mide primero la pantalla entera como región y después un redibujo completo forzado con `console.write`. La línea `H6S med` agrega el tiempo de un UART real, bytes × 10 / 115 200. |
| 13 `teclas` | Teclas del host (R6). Después de «H6S teclado listo», el puente envía `oK`, CR y `ESC[A`. `key_read` con espera recibe cada una por la IRQ 4 con su carácter, su punto de código Unicode (0 en la flecha, R7), scan code y estado. `key_peek` y `key_read` con `how` = 2 ven CR sin retirarlo. Después `key_flush` vacía la cola. Es también la comprobación de que la configuración puede enviar bytes a COM1 de la máquina. |
| 14 `humano` | Carga de D-271 (7): redibujos del peor caso continuos mientras el puente envía 60 letras y CR, una cada 100 ms. No se pierde ninguna y llegan en orden. |
| 15 `linea` | La misma carga con 2000 letras y CR enviadas de una vez. Toda pérdida queda contada: los bytes del UART son las teclas leídas más las perdidas por cola llena, y todo byte enviado llegó al UART salvo que se cuente un desborde. |

COM1 es un socket Unix: QEMU con `-serial unix:…,server` y Fusion con
`serial0.fileType = "pipe"`. `scripts/h6s_puente.py` se conecta a él,
escribe `com1.log` y envía las teclas de los casos 13 a 15 cuando sus
marcas aparecen en COM2.

Las líneas `H6S med …` son las mediciones de D-271 (7), sin umbral: los
bytes de COM1 y el tiempo del cliente de cada operación, y los contadores
totales del servidor. `scripts/compare-baseline.py` las descarta, como las
otras mediciones.
