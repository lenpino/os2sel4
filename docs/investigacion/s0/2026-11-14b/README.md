# Sonda `VIOKBD` en ArcaOS, segunda corrida (14 de noviembre de 2026; Spec H6, R1)

Segunda corrida de `VIOKBD.EXE` (`61d4a58`, SHA-256 `9d2c69ce…80ce6919`),
solo en ventana, con el grupo K ampliado (barrido de `VioGetMode` y origen
del atributo de la fila nueva) y el caso manual con `KEYB US`. Las dos
salidas terminaron con `fin ok=1` y `errorlevel=0`; la autoprueba dio
`apiret=0` y `canarios=1`. La primera corrida está en
`docs/investigacion/s0/2026-11-14/`; sus copias con el sufijo `-1` de la
carpeta compartida eran idénticas byte a byte a esos archivos y no se
repiten aquí. `DLLSCAN-RESUMEN.txt` y `DOSCALL1-ORDINALES.txt` son los
mismos de las recolecciones anteriores.

| Archivo | Sesión | Variante |
| --- | --- | --- |
| `VIOKBD-VENTANA.TXT` | ventana | automática (grupo K) |
| `VIOKBD-MANUAL-VENTANA.TXT` | ventana, `KEYB US` | teclado manual (grupo KM) |

**Repetibilidad.** Fuera de los casos nuevos, `VIOKBD-VENTANA.TXT` es
idéntica a la de la primera corrida, salvo la fila del cursor al empezar
(`autoprueba fila`), que depende de lo que había en la ventana.

**Errores del caso manual, informados por el usuario o visibles en la
salida.** El usuario pulsó F4 cuando se pedía F3 (la salida muestra 0x3E
dos veces). La tecla pedida como «a» dio 0x71, 0x10 («q»). F3 y «a» quedan
observadas en la ventana de la primera corrida (0x00, 0x3D y 0x61, 0x1E).

## Paquete 32TEXT (D-270, condición 1)

`textmode.zip` (SHA-256 `4e82d238…37208450`, 12 archivos) se copió a una
carpeta vacía de `out/textmode/` y se descomprimió allí. Los siete archivos
que también están en `~/os2corpus/originals/Documents/os2powerpc/` tienen el
mismo SHA-256: `readme.32t`, `bsesub.h`, `os2char2.lib`, `vio.doc`,
`kbd.doc`, `mou.doc` y `pmavio.h`. La condición 1 de D-270 se cumple.
`os2char2.dll` no se abrió ni se leyó: mide 18 370 bytes y su SHA-256 es
`855cb0d5db4eb36c20037b1878de5b54aeb9e126907d2510d718db8f8b2dc957`. El
paquete no trae `text32.zip`, y el readme se llama `readme.32t`, no
`readme.t32` como dice su propia lista (líneas 24 a 37). Nada del paquete
se versiona.

## Propuesta cerrada de «Lo observado en R1» (para `docs/specs/H6.md`)

Texto propuesto; la spec no se editó. Todo es observación de ArcaOS 20.45
sobre la VIO y el KBD de 16 bits en modo de texto de 80 × 25, en las
corridas de `docs/investigacion/s0/2026-11-14/` y `2026-11-14b/`, salvo
donde se cita otra fuente.

### Regla general: la sesión es una ventana

Donde la pantalla completa y la ventana difieren, os2sel4 sigue la ventana.
Una sesión de os2sel4 es un búfer lógico sin hardware de video ni foco,
como una ventana VIO de PM y como OS2CHAR en PPC (D-263). Fuente en PPC:
«Full screen sessions are in fact just PM Windows with no border» (*A
First Look*, sección 4.3.4.1, p. impresa 102, física 124). Relación con
OS/2 PPC: sigue PPC.

| Dato | Pantalla completa | Ventana | os2sel4 |
| --- | --- | --- | --- |
| `VioGetMode`, `hres` | 720 | 640 | 640 |
| `VioGetMode`, `full_length` y `partial_length` | 0x1FA0 | 0x0FA0 | 4000, derivado de las dimensiones (filas × columnas × 2) |
| `VioGetMode` con `cb` = 0 | 438 | 0 | 0 |
| `KbdGetStatus` con `cb` = 12 | 0; deja `cb` en 12 | 0; escribe `cb` = 10 | 0; escribe `cb` = 10 |
| KBD con handle distinto de 0 | 445 | 439 | 439 |
| `KbdCharIn` sin espera y `KbdPeek`, sin tecla | 0; escribe solo `fbStatus` = 0 | 0; escribe los 10 bytes, `fbStatus` = 0 y el resto sin valor reproducible | 0; escribe solo `fbStatus` = 0 (excepción a la regla: lo demás de la ventana no es reproducible) |

### Salida de texto: `DosWrite` al handle 1 y `VioWrtTTY`

En los 36 casos, con ANSI activo y con ANSI inactivo, `DosWrite` al handle
1 y `VioWrtTTY` dejan las mismas celdas y el mismo cursor, en las dos
sesiones; `DosWrite` respeta el estado de `VioSetAnsi`. Decide para
`lib/textses`: un solo intérprete para los dos caminos (decisión 2 de la
spec, en su forma condicional). Por eso cada tabla tiene una sola columna
de resultado.

**Controles** (cursor inicial en la fila 2, columna 5, salvo que se diga
otra cosa):

| Caso | Bytes | Observado en `DosWrite` y en `VioWrtTTY` | Decide para `lib/textses` |
| --- | --- | --- | --- |
| CR | `ab` CR `c` | `c` en la columna 0 de la misma fila; cursor (2, 1) | CR lleva a la columna 0 |
| LF | `ab` LF `c` | `c` en (3, 7); cursor (3, 8) | LF baja una fila sin volver a la columna 0; no hay traducción a CR LF (confirma lo pendiente de D-63) |
| CR LF | `ab` CR LF `c` | `c` en (3, 0) | — |
| Tabulación | TAB `x` desde las columnas 0, 3, 7 y 8 | 8, 5, 1 y 8 espacios; `x` en 8, 8, 8 y 16 | espacios hasta el siguiente múltiplo de 8 |
| Tabulación al final | TAB `x` desde la columna 77 | 3 espacios hasta la 79; `x` en (3, 0) | la tabulación llega al final de la fila y sigue en la siguiente |
| Retroceso en la columna 0 | BS `x` en (3, 0) | `x` en (2, 79) | sube a la última columna de la fila anterior |
| Retroceso en medio | `abc` BS `x` | `x` reemplaza a `c` | no borra |
| Campana | `a` BEL `b` | ninguna celda, ningún avance | BEL no escribe ni mueve |
| NUL | `a` NUL `b` | carácter 0x00 en una celda | NUL se escribe |
| ESC suelta | `a` ESC `b` | ANSI activo: se descarta ESC y `b` queda en la columna 6; inactivo: 0x1B en una celda | con ANSI, ESC seguida de algo que no es `[` se descarta |
| Última columna | `XY` en (3, 79) | `X` en (3, 79), `Y` en (4, 0) | pasa a la columna 0 de la fila siguiente |
| Última celda | `XY` en (24, 79) | la pantalla sube; `X` en (23, 79), `Y` en (24, 0) | escribir más allá de la última celda desplaza |
| LF en la última fila | `a` LF `b` en (24, 5) | la pantalla sube; `b` en (24, 6) | LF en la última fila desplaza |

**Atributo** (decisión de la revisión: lo observado, por D-261, 5).
- ANSI activo: cada celda escrita, los espacios de la tabulación y la fila
  nueva del desplazamiento llevan el atributo de ANSI (0x07 después de
  `ESC[0m`).
- ANSI inactivo: se escribe solo el carácter y la celda conserva su
  atributo; los espacios de la tabulación también.
- **Fila nueva con ANSI inactivo** (caso `atr_*`, fondo con un atributo por
  fila y 0x6B en la columna 0 de la última fila): tanto al escribir más
  allá de la última celda como con LF en la última fila, por los dos
  caminos, la fila nueva queda llena de espacios con el atributo **de la
  columna 0 de la última fila antes de desplazar** (0x6B). No es el de la
  celda del cursor (0x28 en el caso de LF) ni el de la última columna
  (0x5A). El texto de `vio.doc` (líneas 3325 a 3329), «atributo de ANSI o
  7», no coincide con lo observado con ANSI inactivo.
- **Lo que la sonda no distingue:** la fila del cursor y la última fila son
  la misma en los dos casos, porque solo se desplaza desde la última fila.

**Secuencias ANSI** (con ANSI activo; con ANSI inactivo todos los bytes
quedan escritos como caracteres):

| Secuencia | Sin parámetro | Un parámetro | Dos parámetros | Fuera de rango | Decide para `lib/textses` |
| --- | --- | --- | --- | --- | --- |
| `ESC[…m` | atributo 0x07 | `ESC[1m`: 0x0F | `ESC[1;31m`: 0x0C | `ESC[99m`: 0x07 | sin parámetro = 0; 1 = intensidad; 31 = rojo (0x04); un valor desconocido no cambia el atributo |
| `ESC[…H` | (0, 0) | `ESC[5H`: (4, 0) | `ESC[5;10H`: (4, 9) | `ESC[99;199H`: (24, 79) | fila y columna desde 1; sin parámetro, 1; se recorta al máximo |
| `ESC[…f` | — | — | `ESC[5;10f`: (4, 9) | — | igual que `H` |
| `ESC[…J` | borra toda la pantalla con 0x20 0x07 y va a (0, 0) | igual | igual | igual | cualquier `J` borra todo y va al origen |
| `ESC[…K` | borra desde el cursor hasta el final de la fila con 0x20 0x07; el cursor no se mueve | igual | igual | igual | cualquier `K` borra hasta el final de la fila |

- `ESC[5z` (final desconocido): se descartan `ESC[5` y la `z` se escribe.
- `ESC[?7h`: se descarta entera. **Inferencia:** el intérprete de ArcaOS
  la reconoce como una orden de modo.
- Secuencia cortada entre dos escrituras (`ab ESC[1;3` y `1mZ`): se completa
  con la segunda; la `Z` queda con 0x0C. Decide: el intérprete guarda el
  estado de una secuencia incompleta entre escrituras.

### Contrato de las funciones (16 bits)

**`VioGetMode` y `cb`** (barrido de 0 a 40 en ventana; todos con APIRET
0). Offsets de los campos de `VIOMODEINFO` de 16 bits por cálculo (fila
«Estructuras de 16 bits que usa la sonda VIOKBD»): 0, 2, 3, 4, 6, 8, 10,
12, 13, 14, 18, 22, 26 y 30; tamaño 34.

| `cb` pedido | `cb` devuelto y bytes llenados |
| --- | --- |
| 0 y 1 | el mismo `cb`; no llena nada |
| 2 | 34 (consulta del tamaño); no llena nada |
| 3 a 34 | se redondea hacia abajo al final del último campo completo: 3→3, 4–5→4, 6–7→6, 8–9→8, 10–11→10, 12→12, 13→13, 14–17→14, 18–21→18, 22–25→22, 26–29→26, 30–33→30, 34→34; llena exactamente ese `cb` |
| 35 a 40 | 12; llena 12 bytes (hasta `vres`) |

**Inferencia:** con un `cb` mayor que 34, la VIO responde con 12, el tamaño
hasta `vres`; no hay explicación documentada en lo consultado. Decide: se
reproduce la tabla tal cual.

**Resto del contrato**

| Caso | Observado | Decide |
| --- | --- | --- |
| `VioGetMode`, `cb` = 34 | tipo 1, color 4, 80 × 25, `hres` 640, `vres` 400, `buf_addr` 0xB8000, `buf_length` 4000 (ventana) | regla general para `hres` y longitudes |
| `VioSetCurPos` fuera de rango | 358 (fila), 359 (columna); el cursor no cambia | — |
| VIO con handle distinto de 0 | 436 | — |
| `VioWrtCharStr` y `VioWrtCellStr` | no mueven el cursor; siguen en la fila siguiente; al final de la pantalla se recortan sin desplazar; fuera de rango, 358 o 359 sin escribir | — |
| `VioWrtCellStr`, `cb` impar | descarta el último byte | — |
| `VioReadCellStr` | `cb` impar se redondea hacia abajo; `cb` = 0 devuelve 0; sigue en la fila siguiente; al final recorta `cb`; fila fuera de rango, 358 | — |
| `VioScrollUp` | 0 líneas: nada; 0xFFFF: llena el rectángulo; fila superior mayor que la inferior: 358; valores mayores que el máximo se recortan (`vio.doc`, REMARKS de `VioScrollUp`); la fila nueva lleva la celda pasada | — |
| `VioGetAnsi` al empezar | 1 (activo) | ANSI activo por omisión (`vio.doc`, línea 2276) |
| `KbdGetStatus` | `cb` = 10: `fsMask` 0x0009, `chTurnAround` 0x000D, `fsInterim` 0, `fsState` 0; `cb` = 0 y 8: 376 | `cb` = 12, regla general |
| `KbdCharIn` con `fWait` = 5 | 375 | — |

### Teclas (`KBDKEYINFO` de 16 bits)

Observación manual en ventana, una tecla por pregunta. `bNlsShift` = 0 en
todas. Cada pulsación llega completa en una sola `KBDKEYINFO`, también las
extendidas: `KbdCharIn` sin espera inmediatamente después no devolvió nada.

| Tecla | `chChar` | `chScan` | `fbStatus` | `fsState` | Corrida |
| --- | --- | --- | --- | --- | --- |
| Espacio | 0x20 | 0x39 | 0x40 | 0x0000 | las dos |
| `!` | 0x21 | 0x02 | 0x40 | 0x0001 | las dos |
| `0` | 0x30 | 0x0B | 0x40 | 0x0000 | las dos |
| `a` | 0x61 | 0x1E | 0x40 | 0x0000 | primera |
| `A` | 0x41 | 0x1E | 0x40 | 0x0001 | las dos |
| `~` | 0x7E | 0x29 | 0x40 | 0x0001 | segunda, `KEYB US` |
| Intro | 0x0D | 0x1C | 0x40 | 0x0000 | las dos |
| Retroceso | 0x08 | 0x0E | 0x40 | 0x0000 | las dos |
| Ctrl+Retroceso | 0x7F | 0x0E | 0x40 | 0x0104 | las dos |
| Tab | 0x09 | 0x0F | 0x40 | 0x0000 | las dos |
| Flecha arriba | 0xE0 | 0x48 | 0x42 | 0x0000 | las dos |
| Flecha abajo | 0xE0 | 0x50 | 0x42 | 0x0000 | las dos |
| Flecha derecha | 0xE0 | 0x4D | 0x42 | 0x0000 | las dos |
| Flecha izquierda | 0xE0 | 0x4B | 0x42 | 0x0000 | las dos |
| F1 | 0x00 | 0x3B | 0x42 | 0x0000 | las dos |
| F2 | 0x00 | 0x3C | 0x42 | 0x0000 | las dos |
| F3 | 0x00 | 0x3D | 0x42 | 0x0000 | primera |
| F4 | 0x00 | 0x3E | 0x42 | 0x0000 | las dos |

Nombres: `fbStatus` 0x40 es `KBDTRF_FINAL_CHAR_IN` (`bsesub.h` (16), línea
264); 0x02 es `KBDTRF_NOT_A_CHAR` en el encabezado de 32 bits
(`os2powerpc/bsesub.h`, línea 94) y no tiene nombre en el de 16 bits.
`fsState` 0x0001 es `KBDSTF_RIGHTSHIFT`, 0x0004 `KBDSTF_CONTROL` y 0x0100
`KBDSTF_LEFTCONTROL` (`bsesub.h` (16), líneas 186, 188 y 194). La tecla de
Mayúsculas pulsada fue la derecha en las tres teclas con Mayúsculas; la
izquierda daría 0x0002 (línea 187) y no se observó.

**Sin observación hasta R8:** `ucUniChar` y `VKey` de la `KBDKEYINFO` de 32
bits, que no existen en 16 bits; se observarán sobre `os2char2.dll`
(D-270).

## Pendiente

Sonda de la IRQ de `time`: «observada antes del plazo» una vez en B
(intento 1 de la línea base de H6); posible carrera al vaciar la
interrupción antes de armar.
