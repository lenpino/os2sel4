# VIOKBD (grupos K y KM)

Observa en ArcaOS la VIO y el KBD de 16 bits nativos (Spec H6, R1; D-261,
5): el contrato de las catorce funciones del subconjunto de la etapa 1 y lo
que hacen `DosWrite` al handle 1 y `VioWrtTTY` con cada byte de control y
con las secuencias ANSI de la lista cerrada (decisión 2 de la spec), con
ANSI activo e inactivo. Diseño: punto 5 del informe de R0 con los cambios
de la decisión 6 de la spec. Lo observado fija la sección «Lo observado en
R1» de `docs/specs/H6.md`.

- **Dual:** desde H6b, R7, con la variante `VIOKBDD.EXE` (`VIOKBD_DUAL`):
  sin manejador de excepciones ni DOSCALLS 354 y 355, que os2sel4 no tiene
  hasta D-105. Es un binario con tres nombres, `VIOKBDD`, `VIOKBDM` y
  `VIOKBD9`, y argv0 (D-169) elige el grupo K, KM o KM9, sin argumentos, en
  los dos sistemas. Escribe `<NOMBRE>.TXT` en el directorio actual y termina
  con `S0 VIOKBD.fin resultado=<código>`. En ArcaOS la corre el grupo `KD`
  de `S0.CMD`; en os2sel4, la imagen `h6bk` (`test/h6bk/README.md`). Reglas
  de comparación: `reglas.txt`. Las corridas con `MANUAL` y `MANUAL9` del 14
  y 15 de noviembre de 2026 quedan como contraste.
- **`PUNTERO`** (solo ArcaOS; D-279, 2): `VioGetCurPos` con `pusRow` en el
  selector de un objeto solo reservado, bajo el manejador de excepciones.
- **`VIOKBDP`** (Spec H7b, R0; D-302): la forma dual de `PUNTERO`, el
  binario dual con el manejador de `lib/xcpt.c` (DOSCALLS 354 y 355).
  argv0 `VIOKBDP` elige `PUNTERO`. Corre en ArcaOS con el grupo `KP` de
  `S0.CMD`, y en os2sel4 solo cuando H7b implemente 354 y 355. El manejador
  termina el proceso con el código 99, sin la línea `fin`.
- **Importaciones:** DOSCALLS `DosWrite` (282), `DosQuerySysInfo` (348),
  `DosExit` (234), `DosOpen` (273), `DosQueryHType` (224), `DosAllocMem`
  (299), `DosFreeMem` (304), `DosSetExceptionHandler` (354) y
  `DosUnsetExceptionHandler` (355); VIOCALLS 21, 9, 15, 19, 13, 10, 24, 7,
  3 y 5; KBDCALLS 4, 22, 13 y 10 (`viokbd16.lnk`). Todas tienen fila en
  `docs/fuentes.md`: las de DOSCALLS en las filas de S0 y las de 16 bits en
  «Ordinales de 16 bits del subconjunto».
- **Excluido de la comparación:** no aplica todavía. En la etapa 2 habrá
  que excluir `time` de `KBDKEYINFO`, las direcciones de `ctx` y los
  selectores de `dir16`.

## Uso

`VIOKBD <archivo> [MANUAL | MANUAL9]`. El handle 1 es el objeto observado, así que
las líneas `S0 VIOKBD.…` van a `<archivo>`. `S0.CMD` le pasa
`OUT\VIOKBD-<sesión>.TXT` (grupo K) u `OUT\VIOKBD-MANUAL-<sesión>.TXT`
(grupo KM), con `<sesión>` tomada de la variable `S0_SESION` (`PANTALLA` o
`VENTANA`), y no redirige la salida estándar. Instrucciones para el
usuario: `VIOKBD-LEEME.TXT`.

## Llamada a 16 bits

Decisión de la primera detención de R1: transición propia, sin runtime de
Open Watcom (`-zl` se mantiene).

- `lib/thunk16.asm`: una sola rutina, `s0_llamar16(dir, args, cb)`, que
  recibe la dirección 16:16, el bloque de argumentos ya en orden `_Pascal`
  y su tamaño; cambia a la pila de 16 bits, salta a `paso16` (segmento
  USE16), que llama a la dirección y vuelve con un `RETF` de 32 bits. Guarda
  y restaura EBX, ESI, EDI, EBP, DS, ES, FS y GS: los registros que preserva
  `_Far16 _Pascal` no tienen fuente.
- `viokbd.c` arma los argumentos y convierte cada puntero con el mapeo de
  compatibilidad, `selector = (dirección >> 13) | 7` y desplazamiento =
  los 16 bits bajos, solo bajo 512 MB (D-03). Antes de cada llamada
  comprueba que ningún búfer cruce un límite de 64 KB; si no se cumple,
  termina con la línea `fallo puntero=` y el código 3.
- La pila de 16 bits y todos los búferes que se pasan a 16 bits están en un
  bloque de 192 KB pedido con `OBJ_TILE`, del que se toman dos bloques de
  64 KB alineados a 64 KB: el primero es la pila y el segundo, los búferes.
  Cada búfer está entre dos canarios, que se comprueban después de cada
  llamada.
- Autoprueba: antes de los casos, `VioGetCurPos` con canarios. Si el código
  no es 0, un canario cambió o las salidas quedaron sin escribir, la sonda
  termina con el código 2.
- `viokbd16.asm` declara las 14 importaciones en el segmento USE16: cada
  `dd` es un fixup de puntero 16:16. `wlink` pone el segmento en un objeto
  marcado `16:16_ALIAS` y genera 15 fixups de tipo 13h (puntero 16:16 con
  el indicador de alias): las 14 importaciones y la dirección de `paso16`.
  Los volcados de `wdump -a` y de `lxdump` están en
  `docs/investigacion/h6/2026-11-14/`. `lxdump` registra
  `LX_E_UNSUPPORTED` en la página de ese objeto, porque `lib/lx` solo
  admite los fixups de D-69: es el dato que la etapa 2 tendrá que
  resolver.

Es código de prueba; si `H6b` lo reutiliza fuera de las pruebas, se revisa
allí.

## Casos

Todos los casos que escriben empiezan con la pantalla de fondo: la fila `r`
llena con la letra `'a' + r % 26` y el atributo `0x1E`. Después de escribir,
la sonda lee toda la pantalla con `VioReadCellStr` y registra las celdas
distintas del fondo como tramos `fila.columna*n=CCAA` (n celdas iguales,
carácter y atributo en hexadecimal), además de `celdas` y `tramos`. Las
filas y columnas salen de `VioGetMode`.

| Grupo | Casos |
| --- | --- |
| Inicio | `htype1` (`DosQueryHType` del handle 1), `autoprueba`, `ansi_inicial` (`VioGetAnsi`), `modo` con `cb` de 34, 0, 2, 3, 12, 14, 30 y 40 |
| Cursor | `setcurpos` dentro de rango, en la última celda, con fila = filas, columna = columnas y 0xFFFF |
| Handles | `VioGetCurPos`, `VioWrtTTY`, `KbdGetStatus` y `KbdCharIn` con handle 1 |
| Escrituras | `VioWrtCharStr` y `VioWrtCellStr` que cruzan el fin de línea y el fin de pantalla, fuera de rango y con `cb` impar; registra si el cursor se movió |
| Lecturas | `VioReadCellStr` con `cb` de 8, 7 y 0, al final de una fila, al final de la pantalla y fuera de rango |
| Desplazamiento | `VioScrollUp` de un rectángulo interior con 1, 0 y 0xFFFF líneas, de toda la pantalla, con el rectángulo invertido y fuera de rango |
| Barrido de modo | `VioGetMode` con cada `cb` de 0 a 40: `apiret`, `cb` devuelto, `llenos` (bytes escritos contando desde el offset 0, con el propio `cb`) y los 48 bytes |
| Atributo de la fila nueva | fondo con un atributo por fila (0x10 + fila) y, en la última fila, 0x6B en la columna 0 y 0x5A en la última; `XY` desde la última celda y `a` LF `b` en la última fila, por los dos caminos y con ANSI activo e inactivo; `VioScrollUp` de toda la pantalla |
| SGR | `ESC[<p>mZ` por `VioWrtTTY` con ANSI activo, desde `ESC[0m`, para cada `p` de 0 a 49 y 16 combinaciones de frente, fondo, intensidad, inverso, parpadeo y oculto; registra la celda de la `Z` (decisión 1 de R4) |
| Bytes | 36 casos, cada uno por `DosWrite` (`dw`) y por `VioWrtTTY` (`tty`), con ANSI activo (`on`) e inactivo (`off`): CR, LF, CR LF, tabulación desde las columnas 0, 3, 7, 8 y antepenúltima, retroceso en la columna 0 y en medio, campana, NUL, ESC suelta, última columna, última celda, LF en la última fila; `ESC[…m`, `ESC[…H`, `ESC[…f`, `ESC[…J` y `ESC[…K` sin parámetro, con uno, con dos y fuera de rango; dos secuencias desconocidas y una cortada al final de la escritura, que sigue en una segunda escritura |
| Teclado | `KbdFlushBuffer`, `KbdCharIn` sin espera, `KbdPeek`, `KbdGetStatus` con `cb` de 10, 0, 8 y 12, y `KbdCharIn` con `fWait` = 5 |
| Manual (KM) | Desde la revisión de R2: los 95 caracteres de 0x20 a 0x7E escritos como una línea dada con `KEYB US`, cada uno leído con `KbdCharIn` con espera (`car_<hex>`, y `distinto` si no coincide). Las 18 teclas de la decisión 7 se observaron en las corridas del 14 de noviembre de 2026 (`61d4a58` y anteriores). Es una observación manual |
| Manual (KM9) | Revisión de la detención de R4: los nueve caracteres sin scan code después de la línea de 95 (`"`, `#`, `'`, `+`, `:`, `;`, `=`, `` ` `` y `\|`), uno por pregunta, con `KbdCharIn` con espera y después sin espera (`tecla_*`, y `distinto` si llega otro carácter). Es una observación manual |

Después de cada caso de bytes, la sonda restaura el atributo con `ESC[0m`
por los dos caminos (con ANSI activo) y el estado inicial de ANSI, y
registra `ansi_no_restaurado` si no lo logra.

De la lista de ASCII imprimible (0x20 a 0x7E) de la decisión 7, el caso
manual pide seis teclas representativas (espacio, `!`, `0`, `a`, `A` y `~`),
no las 95.
