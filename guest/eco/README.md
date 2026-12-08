# ECO.EXE

Programa de demostración de la consola interactiva (Spec H8, R5). Lo compila
`scripts/guest.sh` en `out/guest/ECO.EXE`, enlazado con `TEXT32.LIB`, y lo
arranca la imagen `h8i` (`test/h8i/`).

- Al empezar, borra la pantalla entera con `VioScrollUp` (2000 celdas, que
  sirven para medir el costo de VGA en B) y escribe una cabecera.
- Después repite, con `VioWrtTTY`, cada tecla que lee con `KbdCharIn`:
  - un carácter imprimible, tal cual;
  - Intro como CR LF, Retroceso como retroceso, espacio y retroceso, y Tab
    como Tab;
  - cualquier otra tecla (flecha, función, edición o Ctrl+letra) como
    `<cc:ss>`, su `chChar` y su `chScan` en hexadecimal.
- Esc termina con el código 0. Un `KbdCharIn` fallido termina con 1, un
  `VioWrtTTY` o `VioSetCurPos` fallido con 2, y un `VioScrollUp` fallido con
  3.

No tiene runtime (`-zl`). Importa solo funciones de `TEXT32` y `DosExit`.
