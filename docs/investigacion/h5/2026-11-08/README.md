# Volcado de importaciones del hito 5

Fecha: 8 de noviembre de 2026. Spec H5, R1 (D-226 y D-227).

Los archivos `*.lxdump.txt` son la salida de `out/tools/lxdump` sobre
`out/guest/HITO5.EXE`, `out/guest/HITO5.DLL` y `out/guest/HITO5BM.EXE`, con el
código de `guest/hito5/` de este commit.

## Mapa del hito 5

`HITO5.EXE` importa 15 ordinales de DOSCALLS y dos de HITO5: 234, 256, 257,
273, 281, 282, 299, 304, 311, 331, 333, 334, 335, 336, 349, `HITO5.1` y
`HITO5.2`. `HITO5.DLL` importa `DOSCALLS.282`. Esos 15 ordinales son las 15
APIs del mapa esperado de D-228: no hay ninguna de más ni de menos. La lista
con los nombres está en «Mapa de APIs del hito 5» de `docs/specs/H5.md`.

`HITO5.DLL` tiene los indicadores `40008004`, con inicialización y terminación
por proceso, y ningún objeto compartido, como exige D-148.

## Variante informativa `HITO5BM.EXE`

La variante usa la biblioteca multihilo de Open Watcom (`-bm`) y `_beginthread`
(D-227). No entra en el mapa y no se ejecuta en os2sel4. Importa los 17
ordinales del mapa y seis ordinales de DOSCALLS más, que la biblioteca C
requiere y `HITO5.EXE` no usa:

| Ordinal | API | Estado |
| --- | --- | --- |
| 231 | No identificada en esta revisión | Sin fila en `docs/fuentes.md` |
| 324 | No identificada en esta revisión | Sin fila en `docs/fuentes.md` |
| 326 | No identificada en esta revisión | Sin fila en `docs/fuentes.md` |
| 328 | No identificada en esta revisión | Sin fila en `docs/fuentes.md` |
| 329 | No identificada en esta revisión | Sin fila en `docs/fuentes.md` |
| 348 | `DosQuerySysInfo` | Fila «Nombres de las 11 importaciones» |

Los nombres de esos cinco ordinales no se buscaron hasta agotar el corpus,
porque la variante es solo informativa. Si alguna spec la llega a usar, hay
que documentarlos antes.
