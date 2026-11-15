# Mediciones de carga de R6 (Spec H6, R6; D-271, 6 y 7)

Corrida de `scripts/test-h6s.sh` dentro de `scripts/ci.sh --run`, el 15 de
noviembre de 2026, sobre el código del commit «H6 R6: teclado…».
`A-serial.txt` y `B-serial.txt` tienen las líneas `H6S …` y `time: tsc` de
COM2. En A corre QEMU con hvf y en B, VMware Fusion.

## Canal de entrada

- **Verificado:** B puede enviar bytes a COM1 de la máquina. COM1 de
  Fusion se configura como socket Unix (`serial0.fileType = "pipe"` y
  `serial0.pipe.endPoint = "server"`) y `scripts/h6s_puente.py` se conecta a
  él.
  - Una primera prueba con la imagen `h6s` de R5 mostró que el host recibe
    toda la salida de COM1 por el socket: 66 455 bytes.
  - El caso 13 de `h6snat` muestra que la máquina recibe los bytes del
    host: `oK`, CR y `ESC[A` llegaron como cuatro teclas, por la IRQ 4, en
    A y en B.
- En A, QEMU usa `-serial unix:…,server=on,wait=off`.

## Carga: redibujos del peor caso continuos y teclas del host

Cada redibujo es una `write_cells` de la pantalla entera en la que cambian
todas las celdas: 29 838 bytes de COM1. Entre redibujos, el cliente toma
las teclas de la cola sin esperar. «Bytes del UART» son los bytes que
entregó el drenaje.

| Medida | A, humano | A, línea | B, humano | B, línea |
| --- | --- | --- | --- | --- |
| Bytes enviados por el host | 61 | 2001 | 61 | 2001 |
| Bytes del UART | 61 | 2001 | 61 | 2001 |
| Teclas leídas | 61 | 32 | 61 | 32 |
| Teclas perdidas por cola llena, contadas | 0 | 1969 | 0 | 1969 |
| Desbordes del UART | 0 | 0 | 0 | 0 |
| Errores de línea | 0 | 0 | 0 | 0 |
| IRQ con el FIFO vacío | 16 | 1 | 19 | 1 |
| Esperas del transmisor agotadas | 0 | 0 | 0 | 0 |
| Redibujos durante la fase | 17 | 80 | 20 | 89 |
| Tiempo máximo de ocupación, en µs | 387 483 | 452 921 | 275 745 | 1 055 809 |

El tiempo máximo de ocupación es el máximo desde el arranque de la imagen,
no el de la fase.

- **Verificado:** a ritmo de tecleo humano, una tecla cada 100 ms, llegaron
  las 61 teclas en orden y no se perdió ninguna, en A y en B.
- **Verificado:** a la velocidad de la línea, todo byte enviado llegó al
  UART. Las teclas leídas más las perdidas por cola llena dan exactamente
  los bytes del UART. La cola tiene 32 teclas (`TEXTSES_COLA`), así que
  ninguna pérdida quedó sin contar.
- **Verificado:** las IRQ con el FIFO vacío son normales. La espera del
  transmisor drena los bytes antes de que la IRQ se atienda, y la IRQ
  encuentra el FIFO vacío.
- **Inferido:** no hubo desbordes porque el UART virtual de QEMU y el de
  Fusion no aceptan un byte nuevo mientras el FIFO de recepción está lleno.
  Es control de flujo del emulador, no del 16550 físico. Por eso esta
  prueba no mide desbordes reales.
- **No sé:** por qué en B, durante la fase a la velocidad de la línea, una
  petición ocupó el servidor 1 055 809 µs. En las otras fases el máximo fue
  de 275 745 µs a 452 921 µs. En una corrida anterior fuera de la CI, el
  mismo dato dio 1 314 360 µs. No hubo esperas del transmisor agotadas: el
  límite es de 10 ms por byte.

## Peor caso de R5 con COM1 como socket

Con COM1 como socket, el redibujo del peor caso (29 846 bytes) tardó
382 762 µs en A y 260 781 µs en B. Con COM1 a un archivo, en R5, había
tardado 589 816 µs y 452 669 µs. El tiempo calculado para un UART real
sigue siendo de 2 590 798 µs.

## Diferencia con la línea base en B-s6b, ajena a R6

`compare-baseline.py` contra `out/baseline-H6` dio una diferencia en 60
archivos: en COM1 de B-s6b, `S0 TIEMPO.paso suma` y `media_c`. La suma de
los 320 pasos de `DosSleep(1)` fue 10 416 en lugar de 9920 (320 × 31). Eso
significa que algunos `DosSleep(1)` despertaron un tic tarde.

- Con el código de R6, siete corridas de `test-s6b.sh B` dieron 10 416,
  10 354, 9920 y cuatro veces 10 354.
- Con el código de R5 (`fef1b08`, con los cambios de R6 guardados en
  `git stash`), tres corridas dieron 10 416, 10 354 y 10 354.
- La CI de R5, el mismo día, había dado 9920.
- **Inferido:** la variación es del entorno de B, no de R6. No sé qué la
  cambió durante el día.

**Resolución, después del cierre de R6.** Durante la CI de R6 estaba
abierta en Fusion la máquina virtual de ArcaOS. Con esa máquina en pausa,
tres corridas de `test-s6b.sh B` sobre el código del cierre de R6 dieron
`S0 TIEMPO.paso suma=9920`, y `compare-baseline.py out/baseline-H6 …
--only B-s6b` dio 0 archivos con diferencias en las tres. La diferencia era
un efecto del host.
