# N4: volcado de importaciones de los programas de terceros (D-258)

Fecha: 13 de noviembre de 2026. Spec H5, R3 de H5b (D-236 y D-258).

## Programas

Los aprobó el usuario el 13 de noviembre de 2026: `wdump.exe`, `exe2bin.exe`
y `wtouch.exe`, de la carpeta `binp/` (herramientas para OS/2) del snapshot de
Open Watcom v2 `2026-10-01-Build`. Es el mismo snapshot de la cadena de
compilación: `ow-snapshot.tar.xz`, con el SHA-256 fijado en `toolchain.lock` y
en `build/Dockerfile`. Licencia: Sybase Open Watcom Public License, según el
`license.txt` del snapshot.

Los binarios no se versionan. `scripts/n4-paquete.sh` los toma de
`$WATCOM/binp/` del contenedor para el paquete de ArcaOS, y la imagen `n4` los
tomará de ahí al compilarse. Los SHA-256 de cada sección identifican los
binarios. Se calcularon sobre `$WATCOM/binp/` y sobre las copias del paquete
de ArcaOS, y son iguales.

## Método

Cada `<programa>.exe.lxdump.txt` es la salida de `out/tools/lxdump` sobre el
binario. `lxdump` lee solo la cabecera LX, las tablas del cargador y los
registros de fixups: no desensambla código (D-04). Las líneas `importa` son
la tabla de módulos importados. Las líneas `import` son las importaciones que
usan los fixups, por ordinal (`MÓDULO.n`) o por nombre (`MÓDULO.nombre`). Las
líneas `procedimiento` serían la tabla de nombres de procedimientos
importados. Los tres volcados no tienen ninguna.

## Nombres de los ordinales

- En el mapa del hito 5: los nombres del «Mapa de APIs del hito 5» de
  `docs/specs/H5.md`.
- Fuera del mapa, con fila en `docs/fuentes.md`: los ordinales 224, 254,
  291 y 348 de DOSCALLS y el 6 de NLS, de la fila «Nombres de las 11
  importaciones de `hello.exe`». Esa fila cita dos fuentes secundarias
  independientes que coinciden.
- Fuera del mapa, sin fila: la tabla «DOSCALLS › Entry points» de osFree
  (`osfree/OF-004_os2_modules_doscalls.html` del corpus local), consultada con
  `os2_search` el 13 de noviembre de 2026. El bloque de cada fila está en la
  tabla. Es evidencia secundaria de terceros, con calidad «unverified» en el
  corpus (enmienda de D-04): solo se usan el nombre y el ordinal.
- `NLS.5`: sin nombre verificado. No se encontró una tabla de entradas de NLS
  en el corpus. Una búsqueda de `DosQueryDBCSEnv` en `osfree/` solo halló su
  envoltura de 16 bits en la tabla de DOSCALLS. Una búsqueda por subcadena
  de `NLS.5` no dio resultados, pero recorrió solo 50 000 pasajes y no cubrió
  el corpus completo.

La columna «En el mapa de `api/` de os2sel4» dice si el ordinal tiene entrada
en `api/doscalls.toml` o en `api/nls.toml`. Un ordinal sin entrada se espera
que se registre como desconocido según D-23. Eso se comprobará en la corrida.

## Importaciones

### `WDUMP.EXE`

- Tamaño: 160041 bytes. SHA-256: `859ddf52e85d7e1d31fc1673c8b73bb405f73e87ae0c06e0a13f1fa875036740`.
- Módulos de la tabla de importación, en orden: DOSCALLS, NLS.
- Importaciones por ordinal, según los fixups: 18. Importaciones por nombre: 0 (la tabla de procedimientos importados está vacía).
- En el mapa del hito 5: 8. Fuera del mapa: 10.

| Módulo | Ordinal | Nombre | En el mapa | Fuente del nombre | En el mapa de `api/` de os2sel4 |
| --- | --- | --- | --- | --- | --- |
| DOSCALLS | 223 | `DosQueryPathInfo` | no | osFree, bloque 247 | no |
| DOSCALLS | 224 | `DosQueryHType` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 234 | `DosExit` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 254 | `DosResetBuffer` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 256 | `DosSetFilePtr` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 257 | `DosClose` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 273 | `DosOpen` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 281 | `DosRead` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 282 | `DosWrite` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 291 | `DosQueryCp` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 299 | `DosAllocMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 304 | `DosFreeMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 319 | `DosQueryModuleHandle` | no | osFree, bloque 343 | no |
| DOSCALLS | 321 | `DosQueryProcAddr` | no | osFree, bloque 345 | no |
| DOSCALLS | 348 | `DosQuerySysInfo` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 357 | `DosUnwindException` | no | osFree, bloque 381 | no |
| DOSCALLS | 382 | `DosSetRelMaxFH` | no | osFree, bloque 406 | no |
| NLS | 6 | `DosQueryDBCSEnv` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |

### `EXE2BIN.EXE`

- Tamaño: 27105 bytes. SHA-256: `8363fa697767bbf674bc4a8e6c24ae7967f491608f6e3ceea188a6300ef43c4b`.
- Módulos de la tabla de importación, en orden: DOSCALLS, KBDCALLS, VIOCALLS, NLS.
- Importaciones por ordinal, según los fixups: 15. Importaciones por nombre: 0 (la tabla de procedimientos importados está vacía).
- En el mapa del hito 5: 8. Fuera del mapa: 7.
- Módulos declarados sin ninguna importación: KBDCALLS, VIOCALLS, NLS. Ningún fixup los referencia, ni por ordinal ni por nombre.

| Módulo | Ordinal | Nombre | En el mapa | Fuente del nombre | En el mapa de `api/` de os2sel4 |
| --- | --- | --- | --- | --- | --- |
| DOSCALLS | 224 | `DosQueryHType` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 234 | `DosExit` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 254 | `DosResetBuffer` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 256 | `DosSetFilePtr` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 257 | `DosClose` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 259 | `DosDelete` | no | osFree, bloque 283 | no |
| DOSCALLS | 273 | `DosOpen` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 281 | `DosRead` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 282 | `DosWrite` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 299 | `DosAllocMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 304 | `DosFreeMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 319 | `DosQueryModuleHandle` | no | osFree, bloque 343 | no |
| DOSCALLS | 321 | `DosQueryProcAddr` | no | osFree, bloque 345 | no |
| DOSCALLS | 348 | `DosQuerySysInfo` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 382 | `DosSetRelMaxFH` | no | osFree, bloque 406 | no |

### `WTOUCH.EXE`

- Tamaño: 42421 bytes. SHA-256: `8bd6102c0d2c663ee68213b2e6aa7acf7ef1daee4da5b93ac291a605833f7ee4`.
- Módulos de la tabla de importación, en orden: DOSCALLS, NLS, KBDCALLS, VIOCALLS.
- Importaciones por ordinal, según los fixups: 27. Importaciones por nombre: 0 (la tabla de procedimientos importados está vacía).
- En el mapa del hito 5: 8. Fuera del mapa: 19.
- Módulos declarados sin ninguna importación: KBDCALLS, VIOCALLS. Ningún fixup los referencia, ni por ordinal ni por nombre.

| Módulo | Ordinal | Nombre | En el mapa | Fuente del nombre | En el mapa de `api/` de os2sel4 |
| --- | --- | --- | --- | --- | --- |
| DOSCALLS | 218 | `DosSetFileInfo` | no | osFree, bloque 242 | no |
| DOSCALLS | 219 | `DosSetPathInfo` | no | osFree, bloque 243 | no |
| DOSCALLS | 223 | `DosQueryPathInfo` | no | osFree, bloque 247 | no |
| DOSCALLS | 224 | `DosQueryHType` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 230 | `DosGetDateTime` | no | osFree, bloque 254 | no |
| DOSCALLS | 234 | `DosExit` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 254 | `DosResetBuffer` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 256 | `DosSetFilePtr` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 257 | `DosClose` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 263 | `DosFindClose` | no | osFree, bloque 287 | no |
| DOSCALLS | 264 | `DosFindFirst` | no | osFree, bloque 288 | no |
| DOSCALLS | 265 | `DosFindNext` | no | osFree, bloque 289 | no |
| DOSCALLS | 273 | `DosOpen` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 274 | `DosQueryCurrentDir` | no | osFree, bloque 298 | no |
| DOSCALLS | 275 | `DosQueryCurrentDisk` | no | osFree, bloque 299 | no |
| DOSCALLS | 279 | `DosQueryFileInfo` | no | osFree, bloque 303 | no |
| DOSCALLS | 281 | `DosRead` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 282 | `DosWrite` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 291 | `DosQueryCp` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 299 | `DosAllocMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 304 | `DosFreeMem` | sí | «Mapa de APIs del hito 5» de `docs/specs/H5.md` | sí |
| DOSCALLS | 319 | `DosQueryModuleHandle` | no | osFree, bloque 343 | no |
| DOSCALLS | 321 | `DosQueryProcAddr` | no | osFree, bloque 345 | no |
| DOSCALLS | 348 | `DosQuerySysInfo` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |
| DOSCALLS | 382 | `DosSetRelMaxFH` | no | osFree, bloque 406 | no |
| NLS | 5 | sin nombre verificado | no | — | no |
| NLS | 6 | `DosQueryDBCSEnv` | no | fila «Nombres de las 11 importaciones de `hello.exe`» de `docs/fuentes.md` | sí |

## Comparación

| Programa | Módulos | Importaciones | En el mapa | Fuera del mapa | Fuera del mapa y sin entrada en `api/` |
| --- | --- | --- | --- | --- | --- |
| `WDUMP.EXE` | 2 | 18 | 8 | 10 | 5 |
| `EXE2BIN.EXE` | 4 | 15 | 8 | 7 | 4 |
| `WTOUCH.EXE` | 4 | 27 | 8 | 19 | 14 |

Los tres usan los mismos 8 ordinales del mapa: 234, 256, 257, 273, 281, 282,
299 y 304. Ninguno importa APIs de hilos ni de semáforos.

## Referencia en ArcaOS

Fecha: 13 de noviembre de 2026. `N4.CMD` (`test/n4/N4.CMD`, copiado por
`scripts/n4-paquete.sh`) corrió los tres programas sin argumentos en la VM
de ArcaOS de referencia, en la carpeta vacía `TRABAJO`. Los archivos están en
`arcaos/`:

| Archivo | Contenido |
| --- | --- |
| `<PROG>1.TXT` | Handle 1 del programa, sin cambios |
| `<PROG>2.TXT` | Handle 2 del programa, sin cambios |
| `RESULTADO.TXT` | Código de cada programa y archivos que quedaron en `TRABAJO` |
| `VERSION.TXT` | Salida de `VER /R` en 4OS2 y en `CMD.EXE` |

El sistema informa la versión 4.50, revisión 14.103.

| Programa | Código | Handle 1 | Handle 2 |
| --- | --- | --- | --- |
| `WDUMP.EXE` | 1 | 1798 bytes: cabecera y texto de uso | vacío |
| `EXE2BIN.EXE` | 255 | 673 bytes: cabecera y texto de uso | vacío |
| `WTOUCH.EXE` | 1 | 1148 bytes: cabecera y texto de uso | vacío |

Ningún programa dejó archivos en `TRABAJO`. Los SHA-256 de los binarios de
la carpeta compartida, calculados después de la corrida, son los de este
documento. La comparación con os2sel4 está en
`docs/revisiones/hito5-utilidad.md`.
