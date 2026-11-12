# Imagen S12 (solo B)

Imagen de la Spec S12: los servidores de producción con el servidor de
archivos `files` (`servers/files/`; D-140, D-254 a D-256), en el orden de
`idl/servers.toml`. `objects` abre los archivos con `objref.open` de `files`
(D-256). El límite de espacio es el de producción, `files_space` de
`[limits]` en `idl/servers.toml` (D-245, 8).

La lista de arranque tiene tres programas del invitado, compilados por
`scripts/s0-build.sh`, que corren uno después del otro. Sus tamaños se derivan
del límite: `s0-build.sh` lee `files_space` y lo pasa como `S12_LIMITE`
(D-253, 3). Al terminar cada programa, todos los archivos de la imagen quedan
vacíos.

| Programa | Qué hace |
| --- | --- |
| `S12ARCH.EXE` | Repite los casos 7, 1 (mismo proceso), 2, 3 y 6 de la sonda `ARCHIVOS` (`test/s0/archivos/`), con sus nombres de caso y de campo, y hace las mediciones de R5. |
| `S12FIN.EXE` | Termina con una escritura de varios trozos en curso. |
| `S12VER.EXE` | Comprueba que la terminación liberó la reserva y los handles. |

## `S12ARCH.EXE`

Diferencias con `ARCHIVOS`:
- No usa carpeta de trabajo: `files` no tiene carpetas y un nombre va a `C:\`
  (D-254, 4).
- No usa `DosDelete`, que está fuera de S12. Vacía los archivos con
  `OPEN_ACTION_REPLACE_IF_EXISTS`, para que sus bytes vuelvan al límite. Por
  eso tiene campos `vaciar` donde `ARCHIVOS` tiene `borrar`.
- No lanza procesos hijos. La apertura desde otro proceso está en la imagen
  nativa `s12n`.
- Los escritores de los casos 2 y 3 escriben 64 KB y la mitad del límite
  (fases `_64k` y `_mitad`). Cada fase informa además `desalineadas`: las
  palabras de un escritor cuyo índice no coincide con su desplazamiento
  dividido por 4.
- El caso 6 llena el límite: reemplaza `GRANDE.TMP` con tamaño 0 y escribe
  en bloques de 64 KB, 4 KB, 512 bytes y 1 byte.

Mediciones, con el método de `SINKMED` (`test/s11/README.md`): lotes de al
menos 330 millones de ciclos y 51 lotes por serie, con resultados en ciclos
en COM1.
- `l64k` y `llim`: `DosSetFilePtr` a 0 y `DosRead` de 64 KB y del límite
  completo, por la ventana (D-253, 2). El archivo `GRANDE.TMP` ocupa todo el
  límite y se escribe con una sola llamada.
- `mover`: `DosSetFilePtr` solo, para descontarlo de las lecturas.
- `abrir`: `DosOpen` de un archivo existente con `DosClose` (D-256, 4).

`scripts/s12_medidas.py` las convierte a µs con la línea «time: tsc hz» de
COM2.

## Terminación (`S12FIN.EXE` y `S12VER.EXE`)

En `S12FIN`, el hilo 2 reemplaza `FIN.TMP` y le escribe la mitad del límite
en una sola llamada, que pasa por varias ventanas, una y otra vez. El hilo 1
espera 50 ms y llama a `DosExit(EXIT_PROCESS)`. Lo más probable es que haya
una escritura en curso en ese momento.

`S12VER` hace tres comprobaciones:
- Abre `FIN.TMP` negando lectura y escritura, lo que prueba que no quedó
  ningún objeto abierto de `S12FIN` sobre el archivo. El tamaño que encuentra
  es el que dejaron los trozos escritos antes del fin: un número entero de
  ventanas, a lo sumo la mitad del límite.
- Lo reemplaza con tamaño 0 y le escribe el límite completo con una sola
  llamada. Que la llamada escriba todos los bytes prueba que la reserva de
  `S12FIN` se liberó y que el espacio volvió al límite (D-255, 3).
- Comprueba que un byte más ya no cabe.

`scripts/s12_comprobar.py` comprueba además, en COM2, que los frames en uso
son los mismos después de cada programa: ninguna ventana quedó retenida
(D-223).

## Comprobación

`scripts/s12_comprobar.py` compara con valores exactos:
- **Casos 7 y 1:** son los de la corrida de ArcaOS del 11 de noviembre
  (`docs/investigacion/s0/2026-11-11/`). En una apertura fallida no se compara
  `accion`: ArcaOS deja ahí un valor sin sentido y os2sel4 no lo escribe.
  `handle` vale 0 con los APIRET 5, 12 y 110 (`on_error`, precisión de
  D-128) y se compara; con otro APIRET no se compara.
- **Casos 2 y 3:** se comprueban las garantías por trozo de D-255 (4), con la
  ventana de `GEN_WINDOW_BITS` (los segmentos, la posición y los bytes, en
  `s12_comprobar.py`). El orden de los trozos de los dos escritores no está
  fijado; el de ArcaOS es uno de los permitidos.
- **Caso 6 y `S12VER`:** los valores se derivan de `files_space`.

Las reglas de `scripts/compare-baseline.py` están en `s12arch/reglas.txt` y
`s12ver/reglas.txt`. Excluyen como variables las mediciones y lo que depende
del orden de los trozos. Las líneas de los segmentos (`<fase>_s<k>`) se
quitan en el comparador, porque su número cambia entre corridas.

- Construcción: `scripts/build.sh B s12`.
- Prueba: `scripts/test-s12.sh B`.
