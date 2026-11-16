# Hito 5: utilidad con programas de terceros (N4)

Spec H5, R3 de H5b (D-236 y D-258). Fecha: 13 de noviembre de 2026.

**Resumen.** En ArcaOS, los tres programas cargaron e imprimieron su texto
de uso. En os2sel4, ninguno llegó a ejecutarse, porque los tres fallaron en
la carga. `wdump` importa ordinales de DOSCALLS que os2sel4 no exporta, y
`exe2bin` y `wtouch` declaran el módulo KBDCALLS, que os2sel4 no tiene.
Según D-258 (4), el criterio de N4 es que este informe esté completo, no que
los programas funcionen. Ninguna importación fuera del mapa se implementó.

## Programas y método

- Programas aprobados por el usuario: `wdump.exe`, `exe2bin.exe` y
  `wtouch.exe` de `binp/` del snapshot de Open Watcom v2 `2026-10-01-Build`
  (`toolchain.lock`), con la licencia Sybase Open Watcom Public License.
- Los binarios de ArcaOS y de os2sel4 son los mismos. Se comprobó con
  SHA-256 sobre `$WATCOM/binp/`, las copias del paquete de ArcaOS y las
  copias del CPIO de la imagen `n4` (`out/build-B-n4/test/n4/cpio/`).
  Los valores están en `docs/investigacion/h5/2026-11-13/n4/README.md`.
- Importaciones: el volcado con `lxdump` y los nombres de los ordinales,
  con su fuente, están en `docs/investigacion/h5/2026-11-13/n4/`.
- ArcaOS: `N4.CMD` (`test/n4/N4.CMD`) corrió los tres programas en la VM de
  referencia, en una carpeta de trabajo vacía. Registró los handles 1 y 2 y
  el código de cada uno. Los archivos están en
  `docs/investigacion/h5/2026-11-13/n4/arcaos/`. El sistema informa la
  versión 4.50, revisión 14.103.
- os2sel4: la imagen `n4` en B (`test/n4/`), con `scripts/test-n4.sh B`. El
  arranque terminó en 5 s. El registro de la corrida está en
  `out/h5b-r3-test-n4.log`; `out/` no se versiona, así que las líneas
  pertinentes se citan abajo.

## Limitaciones

- Los tres programas usan el runtime de Open Watcom. No representan
  programas hechos con otros compiladores o bibliotecas, como EMX o kLIBC.
- Los tres corren sin argumentos, porque `startup` no los pasa: `os2_exec`
  no recibe argumentos (D-147). En ArcaOS se corrieron igual, para comparar
  lo mismo. Sin argumentos, cada programa solo imprime su texto de uso.
- Es una sola corrida en cada sistema.

## Resultados por programa

### `wdump.exe`

**Importaciones (documentación: volcado).** 18 por ordinal y ninguna por
nombre, de DOSCALLS y NLS. Hay 8 en el mapa del hito 5 y 10 fuera de él:
DOSCALLS 223 `DosQueryPathInfo`, 224 `DosQueryHType`, 254 `DosResetBuffer`,
291 `DosQueryCp`, 319 `DosQueryModuleHandle`, 321 `DosQueryProcAddr`, 348
`DosQuerySysInfo`, 357 `DosUnwindException`, 382 `DosSetRelMaxFH`, y NLS 6
`DosQueryDBCSEnv`.

**ArcaOS (observación).** Código 1. En el handle 1, la cabecera de Open
Watcom y el texto de uso, de 1798 bytes (`WDUMP1.TXT`). El handle 2 está
vacío. No dejó archivos.

**os2sel4 (observación).**
- Carga: falló. COM2 tiene `os2: carga WDUMP.EXE falla NOT_FOUND ordinal
  DOSCALLS.DLL 357` y `proc: fin pid=1 motivo=3 codigo=0`. No hay línea
  `os2: exec` ni `os2: fin` de este programa.
- Ordinales desconocidos según D-23: ninguno registrado. El programa no
  llegó a llamar a ninguna API.
- Salida: ninguna en COM1. Código: no hay código de salida de OS/2, porque
  el proceso no llegó a correr.

**Diferencias.** ArcaOS ejecuta el programa, y os2sel4 rechaza la carga.

### `exe2bin.exe`

**Importaciones (documentación: volcado).** 15 por ordinal, todas de
DOSCALLS, y ninguna por nombre. Hay 8 en el mapa y 7 fuera de él: 224
`DosQueryHType`, 254 `DosResetBuffer`, 259 `DosDelete`, 319
`DosQueryModuleHandle`, 321 `DosQueryProcAddr`, 348 `DosQuerySysInfo` y
382 `DosSetRelMaxFH`. Su tabla de módulos declara además KBDCALLS, VIOCALLS
y NLS, pero ningún fixup los usa: solo los declara.

**ArcaOS (observación).** Código 255. En el handle 1, la cabecera y el texto
de uso, de 673 bytes (`EXE2BIN1.TXT`). El handle 2 está vacío. No dejó
archivos.

**os2sel4 (observación).**
- Carga: falló. COM2 tiene `os2: carga EXE2BIN.EXE falla NOT_FOUND módulo
  KBDCALLS.DLL 0` y `proc: fin pid=2 motivo=3 codigo=0`.
- Ordinales desconocidos según D-23: ninguno registrado.
- Salida: ninguna. Código: no hay código de salida de OS/2.

**Diferencias.** ArcaOS ejecuta el programa, y os2sel4 rechaza la carga por
un módulo declarado del que el programa no importa nada.

### `wtouch.exe`

**Importaciones (documentación: volcado).** 27 por ordinal y ninguna por
nombre. Hay 8 en el mapa y 19 fuera de él: DOSCALLS 218 `DosSetFileInfo`,
219 `DosSetPathInfo`, 223 `DosQueryPathInfo`, 224 `DosQueryHType`, 230
`DosGetDateTime`, 254 `DosResetBuffer`, 263 `DosFindClose`, 264
`DosFindFirst`, 265 `DosFindNext`, 274 `DosQueryCurrentDir`, 275
`DosQueryCurrentDisk`, 279 `DosQueryFileInfo`, 291 `DosQueryCp`, 319
`DosQueryModuleHandle`, 321 `DosQueryProcAddr`, 348 `DosQuerySysInfo`, 382
`DosSetRelMaxFH`, y NLS 5, sin nombre verificado, y NLS 6
`DosQueryDBCSEnv`. Declara KBDCALLS y VIOCALLS sin importar nada de ellos.

**ArcaOS (observación).** Código 1. En el handle 1, la cabecera y el texto
de uso, de 1148 bytes (`WTOUCH1.TXT`). El handle 2 está vacío. No dejó
archivos.

**os2sel4 (observación).**
- Carga: falló. COM2 tiene `os2: carga WTOUCH.EXE falla NOT_FOUND módulo
  KBDCALLS.DLL 0` y `proc: fin pid=3 motivo=3 codigo=0`.
- Ordinales desconocidos según D-23: ninguno registrado.
- Salida: ninguna. Código: no hay código de salida de OS/2.

**Diferencias.** Las mismas que en `exe2bin`.

## Estado de os2sel4 después de las tres cargas (observación)

Después de cada falla de carga, COM2 tiene una línea `os2: estadisticas`.
Las tres son idénticas: `vmctl=94184,0,0`, `objetos=0,0`, `consola=0` y
`tareas=488466432,0`. No hubo línea `os2: sem`, porque no terminó ningún
proceso OS/2. Ningún servidor escribió una línea de falla.

## Inferencias

- **Carga de `wdump`.** `DOSCALLS.DLL` de os2sel4 exporta solo los ordinales
  que implementa (27 entradas en `out/guest/DOSCALLS.lxdump.txt`). Le
  faltan 223, 319, 321, 357 y 382 de los que importa `wdump`. El cargador
  (`lib/os2exec/registro.c`) se detiene en la primera importación que no
  resuelve e informa solo esa, el 357. Que haya sido el 357 y no el 223
  sugiere que resuelve en el orden de los fixups y no por ordinal. No se
  verificó.
- **D-23.** Describe el ordinal desconocido en el despacho del monitor: la
  llamada devuelve `ERROR_INVALID_FUNCTION` y se registra. Con un
  `DOSCALLS.DLL` que no exporta esos ordinales, la falla ocurre antes, en la
  carga, y el camino de D-23 no se alcanza. Este informe no decide si eso es
  lo deseado. Lo registra para revisarlo junto con el mapa de un hito
  posterior.
- **Módulos declarados sin importaciones.** En os2sel4, un módulo que falta
  impide la carga, aunque el programa no importe nada de él. Que ArcaOS se
  comporte igual cuando falta un módulo declarado no se observó: allí
  KBDCALLS y VIOCALLS existen.
- **Avance hacia la utilidad (D-236).** Para que estos tres programas al
  menos impriman su uso en os2sel4 harían falta los módulos KBDCALLS y
  VIOCALLS, aunque estuvieran vacíos, y las exportaciones de DOSCALLS
  223, 259, 319, 321, 357 y 382. `wtouch` necesita además los ordinales de
  archivos y directorios 218, 219, 230, 263 a 265, 274, 275 y 279, y NLS 5.
  No se sabe cuáles de esas APIs llamaría cada programa en un camino sin
  argumentos. Ninguna se implementa en H5b (D-226, D-258).

## Lo que no se sabe

- Qué haría os2sel4 con cada programa si la carga pasara.
- El nombre de NLS 5 (sin fuente en el corpus consultado).
- Si ArcaOS rechaza la carga cuando falta un módulo declarado sin
  importaciones.

## Corrección (14 de noviembre de 2026)

`exe2bin` y `wtouch` sí importan `KBDCALLS.4` (`KbdCharIn`) y
`VIOCALLS.19` (`VioWrtTTY`), desde un objeto `16:16_ALIAS` con fixups 13h
(16:16 con alias) y 06h (16:32). `lxdump` no listó esas importaciones porque
salta las páginas con fixups que no admite (`LX_E_UNSUPPORTED`). Por eso
este informe dijo que los dos programas declaran esos módulos «pero ningún
fixup los usa». Evidencia: `docs/investigacion/h6/2026-11-14/r2/` (Spec H6,
R2).

## Corrección (16 de noviembre de 2026)

`exe2bin` y `wtouch` importan además DOSCALLS 425 (`DosFlatToSel`), 12
veces, y 426 (`DosSelToFlat`), 3 veces (nombres de `os2386.lib`; fila
«`DosFlatToSel` y `DosSelToFlat`» de `docs/fuentes.md`). Este informe no
los listó porque salió de `lxdump`, que salta la página con fixups que no
admite, y esas importaciones están en esa misma página. Tampoco están en la
lista de entradas provisionales de la decisión 5 de H6. Evidencia:
`wdump -a` de los dos programas, en
`docs/investigacion/h6b/2026-11-16/README.md`, sección 2.2 (Spec H6b, R0).
