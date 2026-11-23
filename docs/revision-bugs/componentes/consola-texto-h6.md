# Consola y núcleo de texto de H6

Estado de BUG-009 a BUG-012: **cerrados** el 23 de noviembre de 2026,
antes de H7, cada uno con su prueba dirigida, que falla antes del arreglo y
pasa después. Se abrieron por inspección en `f5345bd`; las condiciones de
abajo son las de entonces. La verificación consta en el
[informe de la pasada](../h6-2026-11-23.md).

## BUG-009 — P1. La espera de transmisión depende de que responda el reloj

H6 R6 exige acotar la espera del transmisor. Con THRE apagado, si falla
la lectura inicial del reloj y siguen fallando las siguientes, el bucle
vuelve a inicializar el instante de inicio a cero en cada vuelta. La consola
queda ocupada mientras persistan ambas condiciones. Si falla una lectura
posterior a un inicio positivo, la resta sin signo puede agotar el plazo
antes de tiempo. [Lectura del reloj](../../../servers/console/console.c#L79)
y [espera de THRE](../../../servers/console/console.c#L158).

**Cerrado en `26c4d96`.** La espera pasa a `uart_tx_esperar` de
`lib/uart`, con el reloj como función: «sin inicio» ya no es el instante 0,
y una lectura fallida del reloj termina la espera con `IO_ERROR` y la línea
«consola: reloj fallido en la espera del transmisor en …». Prueba:
`espera_transmisor` de `test/uart`, con un reloj simulado que empieza en 0,
falla al inicio, siempre y a mitad de la espera. Con la lógica anterior
fallaba en 4 comprobaciones: la espera no terminaba y el plazo se agotaba
antes de tiempo.

## BUG-010 — P2. Una CSI desconocida deja pulsaciones en la cola

La decisión 7 de H6 exige descartar y contar una secuencia desconocida.
Al recibir `ESC[1:2A`, el teclado entra en descarte con el primer dígito,
vuelve al estado de texto al leer los dos puntos y encola el dígito 2 y la
letra A. Una lectura posterior puede entregar esos caracteres a la aplicación.
[Traductor de entrada](../../../lib/textses/textses.c#L736).

**Cerrado en `25d0108`.** Los bytes de parámetro (0x30 a 0x3F) e
intermedios (0x20 a 0x2F) de ECMA-48 siguen la secuencia, que se descarta
hasta su byte final (0x40 a 0x7E) y se cuenta una vez. Prueba:
`csi_desconocida` de `test/textses`, con `ESC[1:2A` y variantes. Antes del
arreglo fallaba en 6 comprobaciones: el 2 y la A llegaban a la cola.

## BUG-011 — P2. El contador de parámetros ANSI da la vuelta

El intérprete de salida de H6 R4 conserva los ocho primeros parámetros y
descarta el exceso. Cada separador incrementa el contador de ocho bits incluso
después de alcanzar el límite. Cuando vuelve a cero, los dígitos siguientes
pueden modificar el primer parámetro y el intérprete puede aplicar un color
o una posición de cursor distintos de los solicitados.
[Contrato y contador](../../../lib/textses/textses.h#L28) y
[procesamiento del separador](../../../lib/textses/textses.c#L282).

**Cerrado en `a1f42dd`.** El contador satura en `TEXTSES_ANSI_PARAMS` + 1.
Prueba: `parametros_largos` de `test/textses`, con 300 y 255 separadores
seguidos de dígitos y un final `H` y `m`. Antes del arreglo fallaba en 3
comprobaciones: la columna quedaba en 0 en lugar de 6, y la `m` aplicaba
un solo parámetro, 341.

## BUG-012 — P3. La medición de ocupación omite trabajo de teclado

H6 pide medir el tiempo máximo que una petición ocupa el servidor.
Una lectura o consulta de teclado puede drenar la UART y responder a hilos
pendientes sin actualizar el máximo. Durante el dibujo, la medición termina
antes de responder a esos hilos. Si una de estas operaciones es la más lenta,
`text.stats.busy_max_us` subestima el máximo real.
[Lectura de teclado](../../../servers/console/console.c#L747),
[consulta de teclado](../../../servers/console/console.c#L782) y
[fin del dibujo](../../../servers/console/console.c#L228).

**Cerrado en `ff98297`.** Cada petición de `text` y cada `io.write` abren
la medición al recibirse, y `srv_after_reply` la cierra después de la
respuesta, con las operaciones de teclado y el despertar posterior al
dibujo incluidos; el cálculo es `textses_ocupado_*` de `lib/textses`.
Prueba: `ocupado` de `test/textses`, la prueba del host del cálculo. La
función es nueva, así que antes del arreglo la prueba no compilaba; la
falla original era de cableado en `console.c`, que no tiene prueba del
host. El cálculo tiene prueba del host (`ocupado`); el cableado en
`console.c` solo se ejercita en la integración, con las imágenes `h6s` y
`h6bk` de `ci.sh --run`.
