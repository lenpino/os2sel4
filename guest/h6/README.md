# `guest/h6`

Programa de aceptación del hito 6: `H6.EXE` (Spec H6, R8; D-261, D-268,
D-270). C de Open Watcom sin biblioteca C (`-zl`), LX de 32 bits, sin
argumentos. Usa solo las catorce funciones del subconjunto, `DosWrite` y
`DosExit`. `scripts/guest.sh` lo enlaza dos veces con los mismos objetos:

- `H6.EXE`, contra `TEXT32.LIB`, para os2sel4 (imagen `h6`, `test/h6/`);
- `H6ARCA.EXE`, contra `OS2CHAR2.LIB`, para la referencia en ArcaOS sobre
  `os2char2.dll` de IBM. `scripts/h6-paquete.sh` lo copia a la carpeta
  compartida como `H6.EXE`, con `H6.CMD`.

Sus volcados de importaciones (método de D-39) quedan en
`out/guest/H6.imports.txt` y `H6ARCA.imports.txt`.

| Archivo | Contenido |
| --- | --- |
| `text32.h` | Firmas, constantes y offsets de las catorce funciones; también lo usa la sonda `VIOKBD32`. |
| `h6.h` | Tipos, `DosWrite` y `DosExit`, la lista de teclas, la pantalla final y los códigos de salida. |
| `h6ini.asm` | Entrada del EXE (D-37) y su pila. |
| `h6.c` | El programa. |
| `h6.lnk` | Importaciones de `DOSCALLS`; las catorce vienen de la biblioteca. |
| `H6.CMD` | Corrida de referencia en ArcaOS: deja el código de salida en `RESULTADO.TXT` y el informe en `INFORME.TXT`. |
| `H6-LEEME.TXT` | Instrucciones para ArcaOS. |

Lo que espera es «Lo observado en R1» de `docs/specs/H6.md` y la corrida
de `VIOKBD32` (`ucUniChar` y `VKey` de las cuatro teclas). `VioGetMode` se
llama solo con el `cb` completo, 36.

## Clases e informe (D-272, 5)

Cada caso tiene una clase:

- **O, compatibilidad obligatoria:** el mismo resultado en ArcaOS y en
  os2sel4.
- **D, diferencia documentada:** se acepta solo el valor de cada
  referencia, de la lista cerrada del criterio 5 de la spec: el caso 2
  (`cb` devuelto, 36 en os2sel4 y 34 en `os2char2.dll`) y el caso 42
  (`Wait` = 5, 375 en os2sel4 y 0 en `os2char2.dll`).
  Desde el cierre de R8 también los casos 38 y 39, `KbdGetStatus` (0 y
  0009000D en os2sel4; 378 y 0 en `os2char2.dll`).
- **S, sin resolver:** se informaría y quedaría fuera de la aceptación;
  desde el cierre de R8 no hay ninguno.

El programa corre todos los casos, también después de un fallo, salvo
cuando `VioGetMode` no da dimensiones utilizables. Al final escribe el
informe con `DosWrite` al handle 2: la línea `h6: informe primero=<n>` y
líneas `h6: <n><clase>=<valor> …`, ocho casos por línea. El valor de un
caso O es `ok` o `no`; el de un D o un S, el número (el 39, `fsMask` y
`chTurnAround` en hexadecimal); un caso que no corrió aparece como
`<n>?=-`. Cada línea ocupa una fila: se completa con espacios hasta el
ancho menos uno y termina en CR LF. En ArcaOS, `H6.CMD` redirige el handle 2
a `INFORME.TXT`; en os2sel4 el informe queda en la pantalla, arriba de la
pantalla final, y `scripts/h6_comprobar.py` lo lee de COM1. El handle 1 no
se redirige nunca, porque es parte de lo que se prueba.

## Pasos

1. `modo`: `VioGetMode` da `cb` = 36, filas y columnas, y `buf_length` =
   filas × columnas × 2.
2. `flujo`: `DosWrite` de `h6: flujo` en el cursor, en modo flujo, y su
   lectura con `VioReadCellStr` y `VioGetCurPos`.
3. `ansi`: ANSI activo al empezar; `VioSetAnsi` lo apaga y lo enciende.
4. `handles`: un handle 1 da 436 en VIO y 439 en KBD.
5. `borrar`: `VioScrollUp` de toda la pantalla con espacios de atributo
   0x07 (desde aquí, modo pantalla) y su lectura.
6. `escrituras`: `VioWrtTTY` con `ESC[0m` y `ESC[1;31m` desde (2, 5);
   `VioWrtCharStr` y `VioWrtCellStr` sin mover el cursor; el paso a la
   fila siguiente desde la última columna.
7. `errores`: 358 y 359 sin mover el cursor; un `cb` impar de
   `VioReadCellStr` se redondea hacia abajo.
8. `desplazar`: `VioScrollUp` de dos filas, una línea, con la celda pasada.
9. `pantalla`: `DosWrite` en modo pantalla, en la fila 10.
10. `teclado`: `KbdFlushBuffer`, `KbdGetStatus` (`cb` 10, `fsMask`
    0x0009, `chTurnAround` 0x000D), `KbdCharIn` sin espera y `KbdPeek` sin
    tecla (solo `fbStatus` = 0), `Wait` = 5 da 375. Después muestra en la
    fila 20 `H6: pulse en orden: a, Intro, flecha arriba, F1`, y lee: `a`
    con espera; Intro con `KbdPeek` repetido y después sin espera; la
    flecha y F1 con espera. En os2sel4 las teclas las envía el puente
    cuando ese texto aparece en COM1; en ArcaOS las pulsa el usuario.
11. `final`: la pantalla entera con `VioWrtCellStr`, con el carácter y el
    atributo de `H6_CAR` y `H6_ATR` (solo dependen de la fila y la
    columna), su lectura fila por fila y el cursor en (0, 0).

## Códigos de salida

`H6.EXE` termina con `DosExit(EXIT_PROCESS, código)`: 0 si cada caso cumple
su contrato, o el número del primer caso que no lo cumple. Un caso S nunca
da un código.

| Caso | Comprobación |
| --- | --- |
| 1 a 4 | `VioGetMode`: APIRET, `cb` (clase D), dimensiones, `buf_length` |
| 5 a 8 | modo flujo: `VioGetCurPos`, `DosWrite`, cursor, celdas |
| 9, 10 | ANSI al empezar; cambio con `VioSetAnsi` |
| 11, 12 | handle 1: 436 en VIO, 439 en KBD |
| 13, 14 | borrado: APIRET, celdas |
| 15, 16 | `VioSetCurPos`, `VioGetCurPos` |
| 17 a 19 | `VioWrtTTY`: APIRET, celdas y atributos, cursor |
| 20 a 22 | `VioWrtCharStr`: APIRET, celdas, cursor sin mover |
| 23, 24 | `VioWrtCellStr`: APIRET, celdas |
| 25, 26 | última columna: APIRET, celdas |
| 27 a 30 | 358 de la fila, 359 de la columna, 358 de `VioWrtCharStr`, cursor sin mover |
| 31 | `VioReadCellStr` con `cb` impar |
| 32, 33 | `VioScrollUp` de un rectángulo: APIRET, celdas |
| 34 a 36 | `DosWrite` en modo pantalla: APIRET, celdas, cursor |
| 37 | `KbdFlushBuffer` |
| 38, 39 | `KbdGetStatus`: APIRET, valores (clase D) |
| 40, 41 | sin tecla: `KbdCharIn` sin espera, `KbdPeek` |
| 42 | `KbdCharIn` con `Wait` = 5 (clase D) |
| 43 | escribir la lista de teclas |
| 44 a 48 | teclas: `a`, Intro con `KbdPeek`, Intro sin espera, flecha arriba, F1; con `ucUniChar` y `VKey` |
| 49 a 51 | pantalla final: APIRET, lectura, cursor |
