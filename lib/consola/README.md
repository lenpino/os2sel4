# lib/consola

Contratos y enrutador mínimo de la consola (Spec H8, R2; D-306 y D-307).
Código neutro: sin seL4, sin cabeceras de OS/2 y sin dispositivos. Lo
enlaza el servidor `console` (`kal42_consola`), sobre las sesiones de
`lib/textses`.

| Archivo | Contenido |
| --- | --- |
| `consola.h` | Contrato de salida (`struct consola_salida`), resultado (`struct consola_res`), enrutador (`struct consola`) y entradas. |
| `consola.c` | Enrutador: reparto de la salida entre los backends y entrada hacia la sesión activa. |
| `celdas.h`, `celdas.c` | Salida a un dispositivo de celdas (Spec H8, R3; D-308): la parte pura del backend de texto VGA, con su propia sombra. |
| `arch/x86_64/set1.h`, `set1.c` | Traductor de los scancodes del teclado PS/2, set 1, distribución US (Spec H8, R4; D-309, D-316): eventos neutros de la lista cerrada, con `fsState` calculado. |
| `line.h`, `line.c` | Neutral line-editing engine (Spec H10, H10c; D-347, 1 and 2): the rules of the line, the echo and the length limit of each read. |
| `reads.h`, `reads.c` | Reads of the input (Spec H10, H10c; D-347, 4, 6 and 7): the queue of line reads and key reads, the ownership of the line, the rest of the session and the delivery rules of `io.read`. |

Pruebas del host: `test/consola/` (ASan, UBSan y autonomía junto con
`textses.c`), en `scripts/test-host.sh` y en `scripts/mutar.sh` (N2).

## Contratos (D-307)

- **Salida.** Un backend implementa dos funciones, que reciben la sesión
  activa y el nombre de la operación para sus líneas de registro:
  - `directo` envía bytes tal cual, fuera de la sesión: el modo flujo de
    `io.write`, el camino de diagnóstico de `console.write` y el saludo.
  - `dibujar` dibuja los cambios pendientes de la sesión en una sola ráfaga.
  - Cada una devuelve los bytes enviados y si el backend falló. El backend
    registra la causa del fallo.
  - Solo un backend puede dibujar con `textses_dibujar`, porque esa función
    consume las regiones cambiadas de la sesión. Cualquier otro lleva su
    propia sombra (D-308).
- **Entrada.** Un backend entrega al enrutador una de dos cosas:
  - los bytes de un terminal, que decodifica el traductor de `lib/textses`
    (`consola_entrada_terminal`, el backend serie);
  - eventos de tecla neutros ya decodificados (`consola_entrada_tecla`, que
    llama a `textses_tecla_poner`; el backend PS/2 de R4).

  Las dos van a la misma cola, con sus reglas (D-309, 3).

## Enrutador (D-306)

`struct consola` guarda las sesiones, la activa y los backends de salida de
la imagen. Las salidas dibujan la sesión activa y las entradas encolan en
ella. Con una sola sesión no decide nada: existe para que la ruta no cambie
cuando haya varias. No hay cambio de sesión.

- `consola_directo` y `consola_dibujar` llaman a cada backend en el orden
  de la imagen, también después de un fallo. Devuelven la menor cuenta de
  bytes y marcan el fallo si alguno falló.
- Las peticiones del servicio `text` trabajan sobre la sesión del llamador,
  no sobre la activa. Con una sesión son la misma.

## Salida a un dispositivo de celdas (Spec H8, R3)

`celdas.c` es la parte neutra del backend de texto VGA (D-308). El
dispositivo muestra 25 × 80 celdas de dos bytes, carácter y atributo, fila
tras fila: el mismo formato que las celdas de `lib/textses`.

- `consola_celdas_actualizar` compara cada celda de la sesión con la sombra
  propia del backend y escribe en el dispositivo solo las que difieren, con
  el atributo tal cual (el bit 7 es parpadeo, D-308). Devuelve las celdas
  escritas. La primera vez la sombra no es válida, porque el contenido del
  dispositivo es el que dejó el arranque, y se escriben todas.
- `consola_celdas_cursor` da la posición fila × 80 + columna solo cuando
  cambió desde la última vez, o si es desconocida.
- No usa `textses_dibujar`, que es del backend serie (spec, «Lo que fija R2
  para R3»).

La memoria del dispositivo y los registros del cursor los escribe
`servers/console/arch/x86_64/vga.c`.

## Traductor de set 1 (Spec H8, R4)

`arch/x86_64/set1.c` convierte los bytes del teclado PS/2 en eventos neutros
de la lista cerrada de D-309 (2). Es código puro, pero son datos del PC, así
que va en `arch/` (D-143).

- **Bytes:** el código de pulsación, la liberación con el bit 7, el prefijo
  0xE0, los Mayús falsos E0 2A, E0 AA, E0 36 y E0 B6, que se descartan, y
  Pausa (E1 1D 45 E1 9D C5), que se descarta entera. La fuente es la fila
  «Scancodes del set 1» de `docs/fuentes.md`, y solo sirve para decodificar
  la tecla física.
- **Valores:** `chChar`, `chScan` y la marca extendida (`fbStatus` 0x42)
  vienen de ArcaOS (fila «`KBDKEYINFO` de las teclas nuevas de H8 en
  ArcaOS»). F11 y F12 dan `chScan` 0x85 y 0x86. Las teclas de edición dan
  `chChar` 0xE0. Ctrl+letra da la posición de la letra en el alfabeto
  (D-316). Los caracteres imprimibles dan el `chScan` de la tabla de H6. Una
  prueba los compara con el traductor del terminal de `lib/textses`.
- **`fsState`:** se calcula con los bits `KBDSTF_*` a partir del estado de
  Mayús y Ctrl izquierdo y derecho y de los conmutadores Bloq Mayús e
  Insert. Insert cambia antes de su propio evento. Una tecla mantenida
  (repetición) no vuelve a conmutar.
- **Fuera de la lista:** el teclado numérico, Bloq Num, Bloq Despl, Alt y
  AltGr con cualquier tecla, Ctrl con algo que no es una letra, y Mayús o
  Ctrl con las teclas de función, de edición, Esc, Intro, Retroceso o Tab,
  porque no hay observación. Se descartan y se cuentan en `descartadas`.
- **Puerto auxiliar:** `set1_leido` recibe el estado y el byte del 8042, y
  descarta y cuenta (`aux`) los bytes con el bit 5 del estado.

Pruebas: `test/consola/test_set1.c`.

## Line engine and reads (Spec H10, H10c; D-347)

Three parts, kept apart as D-347 (1) asks:

- **Engine** (`line.c`): edits one line from key events and echoes every
  change through a function of the caller. The rules observed in ArcaOS
  (D-347, 1) and the provisional rules of H10c (Spec H10, «Provisional
  rules of H10c», [PROV]) are listed in `line.h`.
- **Limit of each API**: a parameter of each read. The engine stores at most
  `LINE_CAP` (512) bytes. The limit of `io.read` on the console is a constant
  of `servers/console/console.c` (437 bytes, provisional, D-347, 2).
- **Delivery and arbitration** (`reads.c`): the reads wait in one queue, in
  order of arrival, and the first owns the input. A finished line becomes
  the rest of the session after the delivery rule of `io.read`
  (`reads_deliver_io_read`: CR LF, or the bytes before Ctrl+Z). A partly
  consumed rest stays in the session; a line being edited is dropped when
  its read is cancelled. The deferral, the replies and the windows are
  functions of the caller, as in `lib/pipes`.

Host tests: `test/consola/test_line.c`, with ASan, UBSan and the autonomy
test.
