# Sonda `VIOKBD` en ArcaOS, 14 de noviembre de 2026 (Spec H6, R1)

Salidas de `VIOKBD.EXE` (`574fca0`, SHA-256 `aacbd1c6…a336c9de`) en la VM
de ArcaOS de referencia, que informa versión 20.45. Las cuatro corridas
terminaron con `fin ok=1` y `errorlevel=0`. La autoprueba de la transición
a 16 bits dio `apiret=0` y `canarios=1` en las cuatro.

| Archivo | Sesión | Variante |
| --- | --- | --- |
| `VIOKBD-PANTALLA.TXT` | pantalla completa | automática (grupo K) |
| `VIOKBD-VENTANA.TXT` | ventana | automática |
| `VIOKBD-MANUAL-PANTALLA.TXT` | pantalla completa | teclado manual (grupo KM) |
| `VIOKBD-MANUAL-VENTANA.TXT` | ventana | teclado manual |

`DLLSCAN-RESUMEN.txt` y `DOSCALL1-ORDINALES.txt` los escribe
`s0-collect.sh` desde la carpeta `DLLSCAN/` de una corrida anterior; son
idénticos a los de la recolección del 5 de noviembre de 2026 (`2026-11-05b`).

Todo lo de abajo es **observación de ArcaOS 20.45**, no documentación de
IBM. Vale para la VIO y el KBD de 16 bits en modo de texto de 80 × 25
(`VioGetMode`: tipo 1, 4 bits de color, 80 columnas, 25 filas, en las dos
sesiones). La sonda llena cada fila `r` con la letra `'a' + r` y el
atributo `0x1E` antes de cada caso; las celdas se escriben como
`fila.columna` y `CCAA` (carácter y atributo en hexadecimal).

## Pantalla completa frente a ventana

Las 36 × 4 corridas de bytes, los casos de cursor, de escritura, de
lectura y de desplazamiento dan exactamente las mismas líneas en las dos
sesiones. Las diferencias son estas:

| Caso | Pantalla completa | Ventana |
| --- | --- | --- |
| `VioGetMode`, `hres` | 720 | 640 |
| `VioGetMode`, `full_length` y `partial_length` | 0x1FA0 | 0x0FA0 |
| `VioGetMode` con `cb` = 0 | 438 | 0 |
| `KbdGetStatus` y `KbdCharIn` con handle 1 | 445 (`ERROR_KBD_FOCUS_REQUIRED`) | 439 (`ERROR_KBD_INVALID_HANDLE`) |
| `KbdCharIn` sin espera y `KbdPeek`, sin tecla | escribe solo `fbStatus` = 0 | escribe los 10 bytes; `fbStatus` = 0 y el resto con valores sin sentido |
| `KbdGetStatus` con `cb` = 12 | 0; deja `cb` en 12 | 0; escribe `cb` = 10 |
| Teclas del caso manual | `time` distinto en cada tecla; la tecla «a» dio `73 1F` («s») | la tecla «a» dio `61 1E` |

Los nombres de los códigos salen de `bseerr.h` del Toolkit 4.5 (líneas 473,
474, 494, 495, 560, 562, 563 y 569).

## Propuesta de «Lo observado en R1» (para `docs/specs/H6.md`)

El texto siguiente es una propuesta; la spec no se editó.

### Salida de texto: `DosWrite` al handle 1 y `VioWrtTTY`

En los 36 casos, con ANSI activo y con ANSI inactivo, `DosWrite` al handle
1 y `VioWrtTTY` dejan las mismas celdas y el mismo cursor. `DosWrite`
respeta el estado de `VioSetAnsi`. Por eso las tablas tienen una sola
columna de resultado por estado de ANSI.

**Controles** (cursor inicial en la fila 2, columna 5, salvo que se diga
otra cosa):

| Caso | Bytes | ANSI activo y ANSI inactivo | Decide para `lib/textses` |
| --- | --- | --- | --- |
| CR | `ab` CR `c` | `c` en la columna 0 de la misma fila; cursor (2, 1) | CR lleva a la columna 0 |
| LF | `ab` LF `c` | `c` en (3, 7); cursor (3, 8) | LF baja una fila **sin** volver a la columna 0; no hay traducción a CR LF (D-63) |
| CR LF | `ab` CR LF `c` | `c` en (3, 0) | — |
| Tabulación | TAB `x` desde las columnas 0, 3, 7 y 8 | espacios hasta la siguiente columna múltiplo de 8 (8, 5, 1 y 8 espacios); `x` en 8, 8, 8 y 16 | la tabulación escribe espacios hasta el siguiente múltiplo de 8 |
| Tabulación al final | TAB `x` desde la columna 77 | 3 espacios hasta la 79 y `x` en (3, 0) | la tabulación llega al final de la línea y continúa en la siguiente |
| Retroceso en la columna 0 | BS `x` en (3, 0) | `x` en (2, 79) | el retroceso en la columna 0 sube a la última columna de la fila anterior |
| Retroceso en medio | `abc` BS `x` | `x` reemplaza a `c`; nada se borra | retroceso no destructivo |
| Campana | `a` BEL `b` | ninguna celda y ningún avance | BEL no escribe ni mueve |
| NUL | `a` NUL `b` | el byte 0 queda en una celda (carácter 0x00) | NUL se escribe como carácter |
| ESC suelta | `a` ESC `b` | activo: ESC desaparece y `b` queda en la columna 6; inactivo: ESC queda como carácter 0x1B | con ANSI, ESC seguida de algo que no es `[` se descarta y el byte siguiente se escribe |
| Última columna | `XY` en (3, 79) | `X` en (3, 79), `Y` en (4, 0) | al escribir en la última columna, el cursor pasa a la columna 0 de la fila siguiente |
| Última celda | `XY` en (24, 79) | la pantalla sube una fila; `X` queda en (23, 79) e `Y` en (24, 0) | escribir más allá de la última celda desplaza la pantalla |
| LF en la última fila | `a` LF `b` en (24, 5) | la pantalla sube una fila; `b` en (24, 6) | LF en la última fila desplaza la pantalla |

**Atributo.** Con ANSI activo, cada celda escrita (también los espacios de
la tabulación y la fila nueva del desplazamiento) lleva el atributo de
ANSI, que es 0x07 después de `ESC[0m`. Con ANSI inactivo, la sonda
observa que se escribe solo el carácter y que la celda conserva su
atributo (0x1E). La fila nueva del desplazamiento también queda con 0x1E.
**Incertidumbre:** el fondo tiene el mismo atributo en todas las celdas,
así que la sonda no distingue de qué celda sale el atributo de la fila
nueva. `vio.doc` (líneas 3325 a 3329) dice que `VioWrtTTY` usa el atributo
de ANSI o 7; lo observado con ANSI inactivo no coincide con «7».

**Secuencias ANSI** (con ANSI activo; con ANSI inactivo, todos los bytes,
ESC incluida, quedan escritos como caracteres):

| Secuencia | Sin parámetro | Un parámetro | Dos parámetros | Fuera de rango | Decide para `lib/textses` |
| --- | --- | --- | --- | --- | --- |
| `ESC[…m` | `ESC[m`: atributo 0x07 | `ESC[1m`: 0x0F | `ESC[1;31m`: 0x0C | `ESC[99m`: 0x07, sin cambio visible | `m` sin parámetro equivale a 0; 1 enciende la intensidad; 31 es rojo (0x04); un valor desconocido no cambia el atributo |
| `ESC[…H` | `ESC[H`: (0, 0) | `ESC[5H`: (4, 0) | `ESC[5;10H`: (4, 9) | `ESC[99;199H`: (24, 79); la `Z` siguiente desplaza la pantalla | fila y columna desde 1; sin parámetro, 1; los valores mayores se recortan al máximo |
| `ESC[…f` | — | — | `ESC[5;10f`: (4, 9) | — | igual que `H` |
| `ESC[…J` | `ESC[J`: borra toda la pantalla con 0x20 0x07 y lleva el cursor a (0, 0) | `ESC[2J`: igual | `ESC[2;3J`: igual | `ESC[99J`: igual | cualquier `J` borra toda la pantalla y va al origen |
| `ESC[…K` | `ESC[K`: borra desde el cursor hasta el final de la fila, con 0x20 0x07; el cursor no se mueve | `ESC[0K`: igual | `ESC[1;2K`: igual | `ESC[99K`: igual | cualquier `K` borra hasta el final de la fila |

**Otras secuencias.** `ESC[5z` (final desconocido): se descartan
`ESC[5` y la `z` se escribe como carácter. `ESC[?7h`: se descarta entera y
no se escribe nada. **Inferencia:** el intérprete de ArcaOS reconoce
`ESC[?7h` como una orden de modo; no es una secuencia desconocida. Una
secuencia cortada al final de una escritura (`ab ESC[1;3`, seguida de
`1mZ` en otra escritura) se completa con la escritura siguiente: la `Z`
queda con el atributo 0x0C. Vale igual para `DosWrite` que para
`VioWrtTTY`. Decide para `lib/textses`: el intérprete guarda el estado de
una secuencia incompleta entre escrituras.

### Contrato de las funciones (16 bits)

| Caso | Observado | Decide |
| --- | --- | --- |
| `VioGetMode`, `cb` = 34 | 0; llena los 34 bytes: tipo 1, color 4, 80 × 25, `buf_addr` 0xB8000, `buf_length` 4000 | — |
| `VioGetMode`, `cb` = 2 | 0; devuelve `cb` = 34 y no llena nada más | `cb` = 2 consulta el tamaño |
| `VioGetMode`, `cb` de 3, 12, 14 y 30 | 0; llena exactamente `cb` bytes | copia parcial |
| `VioGetMode`, `cb` = 40 | 0; devuelve `cb` = 12 y llena 12 bytes | **sin explicación**; se informa |
| `VioGetMode`, `cb` = 0 | 438 en pantalla completa; 0 en ventana | difiere por sesión |
| `VioSetCurPos` fuera de rango | 358 (fila ≥ 25 o 0xFFFF), 359 (columna ≥ 80 o 0xFFFF); el cursor no cambia | — |
| Handle distinto de 0 | VIO: 436; KBD: 445 en pantalla completa y 439 en ventana | VIO 436; KBD a decidir |
| `VioWrtCharStr` y `VioWrtCellStr` | el cursor no se mueve; una escritura que cruza el final de la fila sigue en la siguiente; al final de la pantalla se recorta, sin desplazar; fuera de rango, 358 o 359 sin escribir | — |
| `VioWrtCellStr` con `cb` impar (5) | escribe 2 celdas y descarta el último byte | — |
| `VioReadCellStr` | `cb` impar se redondea hacia abajo (7 → 6); `cb` = 0 devuelve 0; sigue en la fila siguiente; al final de la pantalla recorta `cb` (20 → 4); fila fuera de rango, 358 | — |
| `VioScrollUp` | rectángulo interior con 1 línea: sube y llena la última fila con la celda; 0 líneas: nada; 0xFFFF líneas: llena todo el rectángulo; toda la pantalla: sube; fila superior mayor que la inferior: 358; fila superior ≥ 25: se recorta a la fila 24 (`vio.doc`, «the maximum value for that parameter is used») | — |
| `VioGetAnsi` al empezar | 1 (activo) en todas las corridas | — |
| `KbdFlushBuffer` | 0 | — |
| `KbdCharIn` sin espera, sin tecla | 0; `fbStatus` sin el bit 0x40 | «sin tecla» = `KBDTRF_FINAL_CHAR_IN` apagado |
| `KbdPeek` sin tecla | igual que `KbdCharIn` sin espera | — |
| `KbdGetStatus` | `cb` = 10: 0, `fsMask` 0x0009, `chTurnAround` 0x000D, `fsInterim` 0, `fsState` 0; `cb` = 0 y 8: 376; `cb` = 12: 0 | — |
| `KbdCharIn` con `fWait` = 5 | 375 | — |

### Teclas (`KBDKEYINFO` de 16 bits)

Observación manual, una tecla por pregunta, igual en las dos sesiones
salvo `time` y lo anotado. Campos: `chChar`, `chScan`, `fbStatus`,
`bNlsShift` y `fsState`. En todas las teclas, `bNlsShift` = 0 y `KbdCharIn`
sin espera inmediatamente después no devolvió nada: cada pulsación llega
completa en un solo `KBDKEYINFO`, también las extendidas.

| Tecla | `chChar` | `chScan` | `fbStatus` | `fsState` |
| --- | --- | --- | --- | --- |
| Espacio | 0x20 | 0x39 | 0x40 | 0x0000 |
| `!` | 0x21 | 0x02 | 0x40 | 0x0001 |
| `0` | 0x30 | 0x0B | 0x40 | 0x0000 |
| `a` (ventana) | 0x61 | 0x1E | 0x40 | 0x0000 |
| `A` | 0x41 | 0x1E | 0x40 | 0x0001 |
| Intro | 0x0D | 0x1C | 0x40 | 0x0000 |
| Retroceso | 0x08 | 0x0E | 0x40 | 0x0000 |
| Ctrl+Retroceso | 0x7F | 0x0E | 0x40 | 0x0104 |
| Tab | 0x09 | 0x0F | 0x40 | 0x0000 |
| Flecha arriba | 0xE0 | 0x48 | 0x42 | 0x0000 |
| Flecha abajo | 0xE0 | 0x50 | 0x42 | 0x0000 |
| Flecha derecha | 0xE0 | 0x4D | 0x42 | 0x0000 |
| Flecha izquierda | 0xE0 | 0x4B | 0x42 | 0x0000 |
| F1 a F4 | 0x00 | 0x3B a 0x3E | 0x42 | 0x0000 |

Nombres de los bits: `fbStatus` 0x40 es `KBDTRF_FINAL_CHAR_IN`
(`bsesub.h` (16), línea 264); 0x02 no tiene nombre en el encabezado de 16
bits y en el de 32 bits es `KBDTRF_NOT_A_CHAR` (`os2powerpc/bsesub.h`,
línea 94). `fsState` 0x0001 es `KBDSTF_RIGHTSHIFT`, 0x0004 es
`KBDSTF_CONTROL` y 0x0100 es `KBDSTF_LEFTCONTROL` (`bsesub.h` (16), líneas
186, 188 y 194).

**No observado.**
- `~` (0x7E): la tecla pulsada dio `chChar` 0xA6 y `chScan` 0x29 con Mayús.
  **Inferencia:** la VM usa una distribución de teclado distinta de la de
  EE. UU.; en la página de códigos 850, 0xA6 es «ª».
- `a` en pantalla completa: dio 0x73, 0x1F («s»). Probablemente se pulsó
  otra tecla; la ventana dio el valor esperado.
- `ucUniChar` y `VKey` de 32 bits no existen en 16 bits: siguen sin
  observación hasta R8, sobre `os2char2.dll` (D-270).

## Decisiones de la revisión de la segunda detención

- **Regla general:** donde la pantalla completa y la ventana difieren,
  os2sel4 sigue la ventana. Una sesión de os2sel4 es un búfer lógico sin
  hardware de video ni foco, como una ventana VIO de PM y como OS2CHAR en
  PPC (D-263). Fuente en PPC: «Full screen sessions are in fact just PM
  Windows with no border» (*A First Look*, sección 4.3.4.1, p. impresa
  102, física 124; el pie de la página física 124 dice «102»). Relación con
  OS/2 PPC: sigue PPC. Se aplica a `hres` (640), a `full_length` y
  `partial_length` (4000, derivados de las dimensiones), a `VioGetMode` con
  `cb` = 0 (0) y a `KbdGetStatus` con `cb` = 12 (escribe `cb` = 10).
- Atributo con ANSI inactivo: lo observado, la celda conserva su atributo
  (D-261, 5).
- KBD con handle distinto de 0: 439.
- `KbdCharIn` sin espera y `KbdPeek` sin tecla: solo `fbStatus` = 0. Es
  una excepción a la regla general, porque los demás bytes que escribe la
  ventana no tienen un valor reproducible.
- Teclas: se repite el caso manual con `KEYB US`, solo en ventana, junto
  con el grupo K ampliado (`61d4a58`). La propuesta se cierra con esa
  corrida.

## Pendientes

- Paquete `textmode.zip`: no estaba en `S0/TEXTMODE/` al recolectar.
- Sonda de la IRQ de `time`: «observada antes del plazo» una vez en B
  (intento 1 de la línea base de H6); posible carrera al vaciar la
  interrupción antes de armar.
