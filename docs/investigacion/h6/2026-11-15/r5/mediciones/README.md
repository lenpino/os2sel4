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

## Peor caso (pedido en la revisión de la detención de R5)

Caso 12 `peor_caso` de `h6snat`, en una corrida posterior de
`scripts/test-h6s.sh` con el código del cierre de R5. Cada celda tiene un
atributo distinto del de sus vecinas, alternando 0xFF y 0xFE, así que cada
una lleva su propia secuencia de atributo, de 14 bytes. El tiempo de un
UART real se calcula como bytes × 10 / 115 200.

| Medida | Bytes | A, en µs | B, en µs | UART real calculado, en µs |
| --- | --- | --- | --- | --- |
| Pantalla entera como región (`write_cells` de 4000 bytes) | 29 838 | 588 986 | 457 716 | 2 590 104 |
| Redibujo completo forzado con `console.write` | 29 846 | 589 816 | 452 669 | 2 590 798 |

`A-serial.txt` y `B-serial.txt` son ahora los de esa corrida. En ella, el
redibujo de una pantalla de espacios volvió a dar 2190 bytes, con 47 828 µs
en A y 35 864 µs en B.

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
