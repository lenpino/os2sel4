# Consola y núcleo de texto de H6

Estado de BUG-009 a BUG-012 en `f5345bd`: abiertos por inspección.
Las condiciones siguientes se deducen del código. La verificación ejecutada
consta en el [informe de la pasada](../h6-2026-11-23.md).

## BUG-009 — P1. La espera de transmisión depende de que responda el reloj

H6 R6 exige acotar la espera del transmisor. Con THRE apagado, si falla
la lectura inicial del reloj y siguen fallando las siguientes, el bucle
vuelve a inicializar el instante de inicio a cero en cada vuelta. La consola
queda ocupada mientras persistan ambas condiciones. Si falla una lectura
posterior a un inicio positivo, la resta sin signo puede agotar el plazo
antes de tiempo. [Lectura del reloj](../../../servers/console/console.c#L79)
y [espera de THRE](../../../servers/console/console.c#L158).

## BUG-010 — P2. Una CSI desconocida deja pulsaciones en la cola

La decisión 7 de H6 exige descartar y contar una secuencia desconocida.
Al recibir `ESC[1:2A`, el teclado entra en descarte con el primer dígito,
vuelve al estado de texto al leer los dos puntos y encola el dígito 2 y la
letra A. Una lectura posterior puede entregar esos caracteres a la aplicación.
[Traductor de entrada](../../../lib/textses/textses.c#L736).

## BUG-011 — P2. El contador de parámetros ANSI da la vuelta

El intérprete de salida de H6 R4 conserva los ocho primeros parámetros y
descarta el exceso. Cada separador incrementa el contador de ocho bits incluso
después de alcanzar el límite. Cuando vuelve a cero, los dígitos siguientes
pueden modificar el primer parámetro y el intérprete puede aplicar un color
o una posición de cursor distintos de los solicitados.
[Contrato y contador](../../../lib/textses/textses.h#L28) y
[procesamiento del separador](../../../lib/textses/textses.c#L282).

## BUG-012 — P3. La medición de ocupación omite trabajo de teclado

H6 pide medir el tiempo máximo que una petición ocupa el servidor.
Una lectura o consulta de teclado puede drenar la UART y responder a hilos
pendientes sin actualizar el máximo. Durante el dibujo, la medición termina
antes de responder a esos hilos. Si una de estas operaciones es la más lenta,
`text.stats.busy_max_us` subestima el máximo real.
[Lectura de teclado](../../../servers/console/console.c#L747),
[consulta de teclado](../../../servers/console/console.c#L782) y
[fin del dibujo](../../../servers/console/console.c#L228).
