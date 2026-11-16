# Hito 6: utilidad con programas de terceros (N4)

Spec H6, R9 (D-236, D-258, D-260). Fecha: 16 de noviembre de 2026.

**Resumen.** `wdump` carga y corre en os2sel4. Su salida y su código, 1,
son los mismos que en ArcaOS. `exe2bin` y `wtouch` todavía no cargan: su
runtime llama a `KbdCharIn` y `VioWrtTTY` de 16 bits con fixups 16:16 que
D-69 no admite, y pasan a la etapa 2 (spec `H6b`). En el hito 5 no cargaba
ninguno de los tres.

## Programas y método

- Los mismos tres programas del hito 5: `wdump.exe`, `exe2bin.exe` y
  `wtouch.exe` de `binp/` del snapshot de Open Watcom v2 `2026-10-01-Build`
  (`toolchain.lock`). Los SHA-256 de las copias del CPIO de la imagen `n4`
  (`out/build-B-n4/test/n4/cpio/`) son los de
  `docs/investigacion/h5/2026-11-13/n4/README.md`.
- ArcaOS: la corrida del hito 5, sin repetir, porque los binarios son los
  mismos (`docs/investigacion/h5/2026-11-13/n4/arcaos/`). El sistema
  informa la versión 4.50, revisión 14.103.
- os2sel4: la imagen `n4` en B, compilada por `scripts/ci.sh --run --limpio`
  sobre el commit del cierre de R8 (`765cc08`), con `scripts/test-n4.sh B`.
  El arranque terminó en 5 s. Las líneas pertinentes de COM2 y COM1 completo
  están en `docs/investigacion/h6/2026-11-16/r9/`.
- Cambios del hito 6 que importan aquí: los módulos `VIOCALLS` y
  `KBDCALLS` existen, sin exportaciones (decisión 4), y 16 entradas de N4
  son provisionales (decisión 5): la DLL las exporta y una llamada sigue el
  camino de D-23.

## Limitaciones

- Las del hito 5: los tres programas usan el runtime de Open Watcom y corren
  sin argumentos (D-147), así que solo imprimen su texto de uso.
- Es una sola corrida en cada sistema.

## Resultados por programa

### `wdump.exe`

**ArcaOS (observación del hito 5).** Código 1. En el handle 1, la cabecera
de Open Watcom y el texto de uso, de 1798 bytes (`WDUMP1.TXT`). El handle 2
está vacío.

**os2sel4 (observación).**
- Carga y corre: `os2: exec WDUMP.EXE pid=1 hmod=1`.
- Entradas provisionales llamadas, en este orden: DOSCALLS 382
  (`DosSetRelMaxFH`) y DOSCALLS 319 (`DosQueryModuleHandle`). Las dos
  siguieron el camino de D-23: `monitor: VMCALL desconocido eax=0x1017e
  eip=0x1ffe01dd DOSCALLS.382` y `… eax=0x1013f eip=0x1ffe015b
  DOSCALLS.319`.
- Fin: `os2: fin pid=1 motivo=exit codigo=1`.
- Salida: COM1, sin la línea `S7 consola` que escribe el servidor `console`
  al arrancar, es idéntica byte a byte a `WDUMP1.TXT` (1798 bytes).

**Diferencias.** Ninguna en la salida ni en el código.

### `exe2bin.exe`

**ArcaOS (observación del hito 5).** Código 255, con el texto de uso de 673
bytes.

**os2sel4 (observación).** La carga falla: `os2: carga EXE2BIN.EXE falla
INVALID_ARGUMENT LX EXE2BIN.EXE 3`. El 3 es `LX_E_UNSUPPORTED` de `lib/lx`.
No llama a ninguna entrada provisional, porque no llega a correr.

**Diferencias.** ArcaOS ejecuta el programa, y os2sel4 rechaza la carga. La
causa es la que documentó R2 (`docs/investigacion/h6/2026-11-14/r2/`): un
objeto `16:16_ALIAS` con fixups 06h y 13h, dos de ellos a `KBDCALLS.4` y
`VIOCALLS.19`. D-69 no los admite, y su soporte es la etapa 2.

### `wtouch.exe`

**ArcaOS (observación del hito 5).** Código 1, con el texto de uso de 1148
bytes.

**os2sel4 (observación).** La carga falla con el mismo motivo: `os2: carga
WTOUCH.EXE falla INVALID_ARGUMENT LX WTOUCH.EXE 3`.

**Diferencias.** Las mismas que en `exe2bin`.

## Comparación con el hito 5

| Programa | Hito 5 en os2sel4 | Hito 6 en os2sel4 | ArcaOS |
| --- | --- | --- | --- |
| `wdump` | No carga: falta DOSCALLS 357 | Corre; código 1 y la salida de ArcaOS | Código 1 |
| `exe2bin` | No carga: falta el módulo `KBDCALLS` | No carga: fixups 16:16 (D-69) | Código 255 |
| `wtouch` | No carga: falta el módulo `KBDCALLS` | No carga: fixups 16:16 (D-69) | Código 1 |

## Inferencias

- **Las entradas provisionales bastan para `wdump` sin argumentos.** Solo
  llama a 382 y 319, y las dos devuelven `ERROR_INVALID_FUNCTION` sin que
  la salida cambie. Con argumentos podría llamar a otras; no se observó.
- **`exe2bin` y `wtouch`.** El objeto 16:16 es código del runtime de Open
  Watcom que llama a la consola de 16 bits (inferencia de R2, no
  verificada). Con la etapa 2, los shims de 16 bits y los fixups 16:16,
  podrían cargar. Qué harían después no se sabe.

## Lo que no se sabe

- Qué entradas provisionales llamaría `wdump` con argumentos.
- Qué harían `exe2bin` y `wtouch` en os2sel4 si la carga pasara.
- El nombre de NLS 5 (sin fuente en el corpus consultado, como en el
  hito 5).
