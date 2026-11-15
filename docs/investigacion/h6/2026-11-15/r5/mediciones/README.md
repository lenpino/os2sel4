# Mediciones de R5 en A y en B (Spec H6, R5; D-271, 7)

Corrida de `scripts/test-h6s.sh` dentro de `scripts/ci.sh --run`, el 15 de
noviembre de 2026, sobre el código del commit «H6 R5: servicio text…».
`A-serial.txt` y `B-serial.txt` tienen las líneas `H6S …` y `time: tsc` de
COM2. En A corre QEMU con hvf y en B, VMware Fusion.

## Redibujo completo

| Medida | A | B |
| --- | --- | --- |
| Bytes de COM1 del redibujo completo | 2190 | 2190 |
| Tiempo máximo de ocupación del servidor, en µs | 46 780 | 37 787 |
| Tiempo del cliente para `cursor_set` con el redibujo, en µs | 46 809 | 37 860 |
| `tty` de 16 387 bytes en dos trozos: bytes de COM1 | 2181 | 2181 |
| `tty` de 16 387 bytes: tiempo del cliente, en µs | 46 100 | 35 581 |

## Bytes de COM1 por operación (paso 4 de `h6snat`, modo pantalla)

| Operación | Bytes | Tiempo del cliente en B, en µs |
| --- | --- | --- |
| `cursor_get`, `read_cells`, `ansi_get`, `ansi_set`, `mode` | 0 | 15 a 26 |
| `cursor_set` | 6 | 51 |
| `write_chars` de 3 caracteres | 15 | 51 |
| `write_cells` de 2 celdas con otro atributo | 26 | 51 |
| `scroll_up` de filas vacías | 0 | 22 |
| `tty` de `x` CR LF | 23 | 51 |

## Lectura

- **Verificado:** el redibujo completo de una pantalla de espacios son
  2190 bytes. Son 2000 caracteres más 25 posiciones de fila, el prefijo y una
  secuencia de atributo. D-271 (7) estimaba unos 4000 bytes: la celda viaja
  como un byte de carácter, y el atributo solo cuando cambia.
- **Verificado:** las consultas, los errores y la reescritura del mismo
  contenido emiten 0 bytes. El cambio de una celda emite como máximo
  24 bytes (casos 5, 6 y 9).
- **Inferido:** 2190 bytes a 115 200 baudios con 10 bits por carácter
  tardarían unos 190 ms en una línea real. A y B dan de 37 ms a 47 ms, es
  decir, unos 17 µs a 21 µs por byte. El UART virtual de QEMU y de Fusion no
  espera el tiempo de la línea. Por eso estas cifras no miden el tiempo de
  ocupación con un UART físico, que es el que decidiría desacoplar la
  transmisión.
- **No sé:** el tiempo con un UART físico. Para medirlo hace falta la
  configuración C o un puerto serie real.
