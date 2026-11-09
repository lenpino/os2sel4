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
| 231 | `DosDevConfig` | osFree, bloque 255 |
| 324 | `DosCreateEventSem` | osFree, bloque 348 |
| 326 | `DosCloseEventSem` | osFree, bloque 350 |
| 328 | `DosPostEventSem` | osFree, bloque 352 |
| 329 | `DosWaitEventSem` | osFree, bloque 353 |
| 348 | `DosQuerySysInfo` | Fila «Nombres de las 11 importaciones» |

Los cinco nombres de osFree vienen de la tabla de DOSCALLS
(`osfree/OF-004_os2_modules_doscalls.html` del corpus local, sección
«DOSCALLS › Entry points»), verificada con `os2_search` en modo literal el 9
de noviembre de 2026. Es evidencia secundaria de terceros (enmienda de D-04):
solo se usan nombres y ordinales. Esos cinco ordinales no tienen fila en
`docs/fuentes.md`, porque la variante es solo informativa. Si alguna spec la
llega a usar, hay que documentarlos antes con su fila.

La biblioteca multihilo de Open Watcom usa semáforos de evento, que quedaron
fuera de SM (D-216). La variante sigue sin entrar en el mapa.

## Referencia en ArcaOS

Fecha: 8 de noviembre de 2026. Spec H5, R2 y R3. `HITO5.CMD` ejecutó
`HITO5.EXE` y `HITO5.DLL` en la VM de ArcaOS de la carpeta compartida, en un
directorio de trabajo vacío. El intérprete de órdenes de la sesión fue 4OS2.

| Archivo | Contenido |
| --- | --- |
| `SALIDA.TXT` | Handle 1 del programa, sin cambios |
| `RESULTADO.TXT` | Código de retorno y tamaño de `HITO5.DAT` |
| `VERSION.TXT` | Salida de `VER /R` en 4OS2 y en `CMD.EXE` |

El sistema informa «The Operating System/2 Version is 4.50» y «Revision
14.103». Esta corrida no registró el número de versión de ArcaOS.

**Resultado observado.** El código de retorno es 0, `HITO5.DAT` mide
210 361 bytes y la salida tiene dos líneas: el resumen y, después,
`hito5.dll: terminacion`. El código 0 indica que pasaron todas las
comprobaciones del programa (tabla de `guest/hito5/README.md`).

**`HITO5.DAT`.** Una comprobación aparte, hecha en macOS con los patrones de
`guest/hito5/hito5.c`, recorrió el archivo. Los primeros 128 000 bytes son
4000 registros íntegros, 1000 por hilo y en orden dentro de cada hilo. Los
441 bytes y los 81 920 bytes siguientes coinciden con sus patrones. El
archivo no se versiona: el orden de sus registros depende de los hilos. Su
SHA-256 en esta corrida fue
`ec67bc8af49bf3e82b4ee758fe2c51d54ec5669b48cdc3b1aadb00db3296c224`, que
identifica solo esta corrida.

**Observación informativa.** En `HITO5.DAT`, los registros consecutivos
cambian de hilo 3999 veces de 3999 posibles, porque los hilos se alternaron
estrictamente bajo el mutex. No es un requisito para os2sel4, porque la
comparación no depende del orden.

**Binarios ejecutados.** SHA-256 de `HITO5.EXE`:
`0db7f69f345664811c64b7c04b79b93f8a7e13a186489c54e96ba7e3f1994451`. SHA-256
de `HITO5.DLL`:
`10260dd890b466215d1604acf6c32418412e82eecaa0805c38e11a6c6c48c4d4`.

**Alcance.** Es una sola corrida en una sola VM. No establece el
comportamiento de Warp 3 o Warp 4 ni el de os2sel4. No se buscó evidencia de
OS/2 PPC para este programa.

`scripts/h5-compare.py` usa `SALIDA.TXT` y `RESULTADO.TXT` como referencia.
