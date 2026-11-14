# H6, R2: corrida de la imagen `n4` con las entradas provisionales

Spec H6, R2. Fecha: 14 de noviembre de 2026. Código en `c598895`. La imagen
`n4` se compiló en B con `scripts/build.sh B n4` y se corrió con
`scripts/test-n4.sh B`, que terminó con «arranque terminado en 5 s». Los
binarios de los tres programas tienen el SHA-256 de
`docs/investigacion/h5/2026-11-13/n4/README.md`.

Archivos:
- `n4-com2.txt`: las líneas de COM2 de carga, ejecución, D-23 y fin.
- `n4-com1.log`: COM1 completo.
- `EXE2BIN.fixups.txt` y `WTOUCH.fixups.txt`: objetos y tabla de fixups
  según `wdump -a` de Open Watcom (metadatos LX, D-162).
- `lxdump-rechazos.txt`: módulos importados y páginas que `lxdump` no lee.

## Resultado por programa (observación)

**`WDUMP.EXE`.** Carga y corre. Llamó a dos entradas provisionales, en este
orden: DOSCALLS 382 (`DosSetRelMaxFH`) y DOSCALLS 319
(`DosQueryModuleHandle`). Las dos siguieron el camino de D-23 y
devolvieron `ERROR_INVALID_FUNCTION`; COM2 tiene, por ejemplo,
`monitor: VMCALL desconocido eax=0x1017e eip=0x1ffe01dd DOSCALLS.382`.
Terminó con código 1, igual que en ArcaOS. Su salida en COM1, sin la línea
`S7 consola` que escribe el servidor `console` al arrancar, es idéntica
byte a byte a `docs/investigacion/h5/2026-11-13/n4/arcaos/WDUMP1.TXT`
(1798 bytes).

**`EXE2BIN.EXE` y `WTOUCH.EXE`.** Ya no fallan por el módulo KBDCALLS, pero
la carga falla después: `os2: carga EXE2BIN.EXE falla INVALID_ARGUMENT LX
EXE2BIN.EXE 3`, y lo mismo con `WTOUCH.EXE`. El 3 es `LX_E_UNSUPPORTED`
de `lib/lx`. No llamaron a ninguna entrada provisional, porque no llegaron a
correr.

## Causa del rechazo (documentación del binario: `wdump -a`)

Los dos programas tienen un objeto 1 marcado `16:16_ALIAS` (flags
0x1005) con fixups que D-69 no admite:
- 6 fixups de tipo 06h (puntero 16:32) a direcciones del objeto 2;
- 6 fixups internos de tipo 13h (puntero 16:16 con el indicador de alias)
  al objeto 1;
- 2 fixups de tipo 13h a importaciones por ordinal: KBDCALLS 4
  (`KbdCharIn`) y VIOCALLS 19 (`VioWrtTTY`), según la fila «Ordinales de
  16 bits del subconjunto» de `docs/fuentes.md`.

Los tipos de fixup se interpretan con la especificación LX, §3.13 (fila
«Fixups de 16 bits del LX» de `docs/fuentes.md`).

## Correcciones a documentos anteriores

- `docs/revisiones/hito5-utilidad.md` dice que `exe2bin` y `wtouch`
  declaran KBDCALLS y VIOCALLS «pero ningún fixup los usa». Es falso: los
  dos importan `KBDCALLS.4` y `VIOCALLS.19` por fixups 16:16. El error vino
  de `lxdump`, que salta las páginas cuyos fixups no admite
  (`LX_E_UNSUPPORTED`) y no lista sus importaciones.
- La decisión 4 de la spec H6 dice que `exe2bin` y `wtouch` «solo los
  declaran». La inferencia no verificada de esa misma decisión, «un LX de
  32 bits que los llama necesita fixups de 16:16, que D-69 rechaza», queda
  confirmada por estos dos programas.

**Inferencia:** el objeto 16:16 es código del runtime de Open Watcom que
llama a la consola de 16 bits; los tres programas usan ese runtime
(`hito5-utilidad.md`, «Limitaciones»), pero `wdump` no tiene ese objeto.
No se verificó qué función del runtime lo usa.
