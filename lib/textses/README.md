# lib/textses

Núcleo puro de la sesión de texto (Spec H6, R4; D-263, D-266). Código
neutro: sin seL4, sin cabeceras de OS/2 (regla A1) y sin símbolos externos.
El servidor `console` lo usará en R5 y R6; la fachada `TEXT32` traduce sus
estados a APIRET en R7. Desde H8 (R2), `console` lo usa a través del enrutador
de `lib/consola` (D-306).

| Archivo | Contenido |
| --- | --- |
| `textses.h` | Dimensiones (`TEXTSES_FILAS` × `TEXTSES_COLUMNAS`, 25 × 80, definidas solo aquí), `struct textses`, estados neutros y la interfaz. |
| `textses.c` | Búfer, escritura TTY e intérprete ANSI, operaciones de VIO, máquina de modos, dibujo y teclado. |

Pruebas del host: `test/textses/` (ASan, UBSan y autonomía), en
`scripts/test-host.sh` y en `scripts/mutar.sh` (N2).

## Comportamiento

Cada regla sigue una fila de «Lo observado en R1» de `docs/specs/H6.md` y
cita esa fila en el código. Lo que la sonda no observó está marcado «not
observed» en el código; la lista está abajo.

- **Escritura TTY** (`textses_escribir` para `io.write` y
  `textses_vio_tty` para `VioWrtTTY`): el mismo intérprete en los dos
  caminos. CR, LF sin volver a la columna 0, tabulación hasta el siguiente
  múltiplo de 8, retroceso no destructivo que sube a la fila anterior,
  campana sin efecto, NUL como carácter, ajuste en la última columna y
  desplazamiento en la última fila. Con ANSI activo la celda toma el
  atributo de ANSI; con ANSI inactivo conserva el suyo, y la fila nueva del
  desplazamiento toma el atributo de la columna 0 de la última fila.
- **ANSI** (lista cerrada de la decisión 2): `ESC[…m` por la tabla del
  barrido de R4 (fila «`ESC[…m` en ArcaOS» de `docs/fuentes.md`): 0, 1, 4,
  5, 7, 8, 30 a 37 y 40 a 47; los demás no cambian el atributo;
  `ESC[f;cH` y `ESC[f;cf` desde 1 y recortados, cualquier `ESC[…J` (toda la
  pantalla y el origen) y cualquier `ESC[…K` (hasta el final de la fila).
  Un final desconocido descarta los parámetros y escribe el byte final;
  `ESC[?…` se descarta entera; ESC seguida de algo que no es `[` se
  descarta y el byte siguiente se escribe; una secuencia cortada sigue en
  la escritura siguiente.
- **VIO:** cursor, escritura de caracteres y de celdas sin mover el cursor
  (siguen en la fila siguiente y se recortan al final de la pantalla),
  lectura con `cb` redondeado hacia abajo, desplazamiento de un rectángulo
  con recorte al máximo, y el indicador de ANSI.
- **Modos** (decisión 3): la sesión empieza en flujo. La primera llamada de
  VIO que cambia la pantalla o el cursor y termina bien la pasa a pantalla,
  para siempre. Las consultas, `VioSetAnsi`, las llamadas que fallan y las
  que no cambian nada (0 bytes, 0 líneas) no cuentan.
- **Dibujo** (`textses_dibujar`): en flujo no emite nada (los bytes fueron a
  COM1 sin cambios, D-63). En pantalla emite, la primera vez, el prefijo fijo
  `ESC[0m ESC[2J` y todas las celdas. Después emite solo el tramo de cada
  fila entre la primera y la última celda que difieren de lo que muestra el
  terminal (la copia `sombra`), y al final la posición del cursor. Así,
  reescribir el mismo contenido no emite nada (D-271, 3).
  `textses_desalinear` (decisión C de la IDL de R5) hace que el siguiente
  dibujo sea un redibujo completo.
- **Teclado** (decisión 7): ASCII imprimible con su scan code observado
  con `KEYB US` (fila «Scan codes de ASCII imprimible en ArcaOS») y el
  estado 0x0001 si necesita Mayúsculas (decisión 3 de R4); los 95 tienen
  scan observado; Intro, retroceso (0x7F y 0x08 dan 0x08 con scan 0x0E), Tab,
  las cuatro flechas (0xE0 y el scan) y F1 a F4 (0x00 y el scan). Esc sola
  abre siempre una secuencia; una desconocida se descarta y se cuenta una
  vez. Una CSI desconocida se descarta entera, con sus bytes de parámetro
  (0x30 a 0x3F) e intermedios (0x20 a 0x2F), hasta el byte final (0x40 a
  0x7E, ECMA-48) o el primer byte que no puede estar en ella (BUG-010). La
  cola es de `TEXTSES_COLA` teclas; una llena descarta la nueva y la cuenta.
- **Eventos neutros** (`textses_tecla_poner`; Spec H8, R2; D-309, 4): un
  backend que ya decodificó la tecla, como el PS/2 de R4, la pone en la
  misma cola con la misma función de encolado que la entrada del terminal.
  Una cola llena la descarta y la cuenta en `teclas_perdidas`. No toca el
  estado del traductor: una secuencia del terminal cortada sigue con sus
  bytes siguientes, y el evento queda en la cola en el orden en que llegó.
- **Ocupación** (`textses_ocupado_inicio` y `textses_ocupado_fin`; D-271, 7):
  el tiempo máximo que una petición ocupa el servidor, en µs, entre la
  recepción y el fin de todo su trabajo. Un fin sin inicio, o un segundo
  fin, no cambia nada; un reloj que retrocede cuenta 0 (BUG-012).

## Decisiones de os2sel4 sobre el terminal (no son datos de OS/2)

El dibujo por COM1 usa ANSI estándar de terminal (VT100 y sucesores). Lo
propone el informe de R4:

- Atributo: siempre la secuencia completa `ESC[0;…;3<f>;4<b>m`, con `1` si
  el bit 3 (intensidad del frente) está encendido y `5` si el bit 7 lo está.
  El color VGA (bit 0 azul, 1 verde, 2 rojo) se convierte al índice ANSI
  (bit 0 rojo, 1 verde, 2 azul). Empezar con `0` deja al terminal en un
  estado conocido sin seguir su estado anterior.
- Caracteres: ASCII imprimible tal cual; cualquier otro byte se dibuja como
  `?` hasta que se decida la página de códigos (por ejemplo, CP850 a UTF-8).
  Así ningún byte de una celda se interpreta como control del terminal
  (C0 o C1).

## No observado (elecciones provisionales)

- Retroceso en (0, 0): el cursor no cambia.
- Bytes de control distintos de CR, LF, BS, TAB, BEL y NUL: se escriben como
  carácter, igual que NUL.
- Un byte final de `ESC[` que no es letra: se escribe, igual que `z`.
- Más de `TEXTSES_ANSI_PARAMS` parámetros: se descartan los que sobran,
  con cualquier cantidad de separadores, sin cambiar los aceptados
  (BUG-011); un valor mayor que 9999 queda en 9999.
- Fila y columna fuera de rango a la vez: gana la fila. Columna fuera de
  rango en `VioReadCellStr` y columna izquierda mayor que la derecha en
  `VioScrollUp`: estado de columna.
- Cola de teclado llena: se pierde la tecla nueva y se cuenta.
- `ESC[4m` y `ESC[8m` solo se observaron desde 0x07: la tabla cambia solo el
  frente (inferencia).
