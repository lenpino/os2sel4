# H6, R0: evidencia y alcance de la consola de texto

Spec H6, R0 (`docs/specs/H6.md`, esbozo de `a51ac38`). Fecha: 13 de
noviembre de 2026. Este documento reúne evidencia y propone alcance. No se
escribió código de producción, no se cambió la IDL, el mapa ni las imágenes,
y no se corrió ninguna sonda en ArcaOS. `docs/fuentes.md` no se tocó.

**Resumen.** Las bibliotecas de importación de IBM dan los ordinales de todo
el subconjunto, en 16 bits (`os2286.lib`, corroborado por `os2386.lib`) y en
32 bits (`os2char2.lib`), y dan con fuente de IBM los nombres de N4, incluido
NLS 5 (`DosQueryCtryInfo`). Las doce funciones del subconjunto tienen
equivalente de 32 bits; hay una discrepancia dentro de 32TEXT en
`KBDKEYINFO.VKey` y quedan por decidir el módulo de 32 bits y el dibujo por
COM1.

## Método y procedencia

- **Plan E7.** `python3 -m context_e7 plan --task-id h6-r0-vio-kbd
  --task-type api_contract --target-platform x86 --mcp --json`, ejecutado en
  macOS desde `~/os2corpus`. La salida está en `e7/plan-api.json`. El plan
  **no** está degradado: `mcp_version` 1.5.0 y `mcp_index_generation`
  `sha256:a358a21e…600f9a`. Tiene una advertencia: las fichas E5 se
  generaron con otro índice (`e5_stale: true`), así que no se usó ninguna
  ficha E5 como evidencia. El plan eligió la ruta `console.vio` y la receta
  `verify-api-contract`, y señaló el hallazgo candidato
  `F-20261113-32TEXT-001` («32TEXT x86: distinguir de PPC y citar
  `bsesub.h` por ruta completa»), que se respetó.
- **Textos de 32TEXT y del toolkit.** El MCP `os2-library` indexa
  `os2powerpc/vio.doc`, `os2powerpc/kbd.doc`, `os2powerpc/bsesub.h` y el
  `bsesub.h` del toolkit como texto por líneas. El `document_id` de cada uno
  es el SHA-256 del original, y coincide con el calculado sobre
  `~/os2corpus/originals/Documents/` (tabla de abajo). Por eso los
  localizadores de este informe son **líneas del archivo original**. Se
  recuperaron con el MCP los fragmentos de `VioWrtTTY` (`vio.doc`, líneas
  3235 a 3353 y 3354 a 3432) y de `KbdCharIn` (`kbd.doc`, líneas 1 a 103); el
  resto se leyó del original con números de línea. En el índice, los cuatro
  figuran como `ibm_official`, procedencia `inferred`, calidad `suspect` y
  contenido sin verificar. Una cita verificada aquí no es una revisión
  semántica.
- **Bibliotecas OMF (`.lib`).** El MCP no las indexa. Se leyeron en el
  contenedor `os2sel4-build` con el Open Watcom de `toolchain.lock`
  (snapshot `2026-10-01-Build`): `wlib -q -l` («Open Watcom Library Manager
  Version 2.0 beta Oct 1 2026 06:28:47 (64-bit)») y `dmpobj` («Open Watcom
  OMF Dump Utility Version 2.0 beta Oct 1 2026 06:38:15 (64-bit)»). `wlib
  -l` lista los símbolos, pero no los ordinales; `dmpobj` decodifica los
  registros COMENT de clase A0h (IMPDEF, «DLL Import by Ordinal»), que dan
  símbolo, módulo y ordinal. Es leer registros de importación, no código.
  `lib/impdef.py` extrae esos registros de la salida de `dmpobj` a
  `lib/<lib>.impdef.tsv` (módulo, símbolo, ordinal, tipo). La salida completa
  de `dmpobj` se conserva solo para `os2char2.lib`
  (`lib/os2char2.dmpobj.txt`); las de `os2286.lib` (2,1 MB) y `os2386.lib`
  (3,4 MB) no se versionan y se identifican por su SHA-256.
- **Comprobaciones sobre las tablas.** En `os2286.lib`, ningún símbolo de
  VIOCALLS o KBDCALLS tiene dos ordinales, y ningún ordinal tiene dos
  funciones distintas (los alias `VIO16xxx` y `VIOxxx` comparten ordinal).
  Las 83 funciones de VIOCALLS y KBDCALLS de `os2286.lib` aparecen también en
  `os2386.lib` (como `VIO16xxx` y `KBD16xxx`) con el mismo ordinal: no hay
  ninguna diferencia. `os2char2.lib` tiene 89 importaciones, todas del módulo
  `OS2CHAR2`, sin ordinales repetidos.

| Archivo (bajo `~/os2corpus/originals/Documents/`) | SHA-256 |
| --- | --- |
| `os2powerpc/os2char2.lib` | `7cd57eae80ab8acf14432e14dcb3e37a59e3a60ab368a52fdadbd4144ca7e1a9` |
| `OS2DOC/os2286.lib` | `63a9be17c3b995b452698ce698ac581c305b29008c401f6b72ebefbcb454c698` |
| `OS2DOC/os2toolkit45/lib/os2386.lib` | `60cb80db67ef52a9baff4f3e9233be8271fae2dc9364e525cd0db52d2bc4f1a3` |
| `os2powerpc/bsesub.h` | `5338e3f17347fa4ec6cc1ac767174c00e433cf026b9efffe08733bb4ab493f38` |
| `os2powerpc/vio.doc` | `a22e7d54dc60282b006bd369330999a04eeb0d313a5ca6d6bf6253490ec5cfcf` |
| `os2powerpc/kbd.doc` | `2fa3ab5cbcef23ee62862fba6f81898f7f181bcd34d4e7117b14741e185d1002` |
| `os2powerpc/readme.32t` | `290748e99da20b9cbf5d83831bd57f46e0ba100f2a4ce864295f649467befabc` |
| `OS2DOC/os2toolkit45/include/os2tk45/bsesub.h` | `1b6333a0e1ec53f4f308a5cbf118c19d1345e9f056fede6a481a185a23941e31` |
| `OS2DOC/os2toolkit45/include/os2tk45/os2def.h` | `f72b5bf94834e31c034c43c319c3be6eded6556cb544d5677943daab56ae4c9d` |
| salida de `dmpobj` de `os2char2.lib` | `4ea07091b56afa2a7738b35ec32c836e3c06862e6993c015573d49bea52a77ec` |
| salida de `dmpobj` de `os2286.lib` (no versionada) | `6238180f9e7a4340289e7f6339445f4c7c543bd8b866cd1b29c71ace60f4b1f8` |
| salida de `dmpobj` de `os2386.lib` (no versionada) | `0dd3c5b3ea470674238fab197cc5996e1d0048c4e9547b944486c779f13a350b` |

Para reproducir las tablas: copiar cada `.lib` a `/tmp` en el contenedor,
ejecutar `dmpobj <lib> > <lib>.dmp` y después `python3 -I lib/impdef.py
<lib>.dmp`.

Abreviaturas: «32TEXT» es el paquete beta de IBM del 12 de julio de 1995
(`os2powerpc/readme.32t`, líneas 1 a 3), con `vio.doc`, `kbd.doc`,
`bsesub.h` y `os2char2.lib`. «`bsesub.h` (32)» es `os2powerpc/bsesub.h` y
«`bsesub.h` (16)» es `OS2DOC/os2toolkit45/include/os2tk45/bsesub.h`.

## 1. Subconjunto de la etapa 1

Las doce funciones propuestas por la spec están documentadas en 32TEXT y
declaradas en `bsesub.h` (32). Todas usan `APIENTRY`, que el toolkit define
como `_System` (`os2def.h`, línea 45), y devuelven `APIRET`. El ordinal de 32
bits es el de `os2char2.lib` (módulo `OS2CHAR2`); solo cuenta si se elige la
opción B del punto 7.

| Función | Firma de 32 bits (`bsesub.h` (32), línea) | Documentación (`vio.doc`/`kbd.doc`, líneas) | Ordinal `OS2CHAR2` |
| --- | --- | --- | --- |
| `VioGetMode` | `(PVIOMODEINFO pvioModeInfo, HVIO hvio)`, 522 | 755–891 | 15 |
| `VioGetCurPos` | `(PULONG pusRow, PULONG pusColumn, HVIO hvio)`, 515 | 605–641 | 12 |
| `VioSetCurPos` | `(ULONG ulRow, ULONG ulColumn, HVIO hvio)`, 593 | 2329–2366 | 38 |
| `VioWrtTTY` | `(PCH pch, ULONG cb, HVIO hvio)`, 629 | 3278–3332 | 52 |
| `VioWrtCharStr` | `(PCH pchStr, ULONG cb, ULONG ulRow, ULONG ulColumn, HVIO hvio)`, 613–614 | 3006–3056 | 47 |
| `VioWrtCellStr` | `(PCH pchCellStr, ULONG cb, ULONG ulRow, ULONG ulColumn, HVIO hvio)`, 610–611 | 2952–3003 | 46 |
| `VioReadCellStr` | `(PCH pchCellStr, PULONG pcb, ULONG ulRow, ULONG ulColumn, HVIO hvio)`, 552–553 | 1585–1639 | 25 |
| `VioScrollUp` | `(ULONG ulTopRow, ULONG ulLeftCol, ULONG ulBotRow, ULONG ulRightCol, ULONG cbLines, PBYTE pCell, HVIO hvio)`, 583–585 | 2132–2195 | 34 |
| `KbdCharIn` | `(PKBDKEYINFO CharData, ULONG Wait, HKBD hkbd)`, 207 | `kbd.doc` 15–58 | 60 |
| `KbdPeek` | `(PKBDKEYINFO pkbci, HKBD hkbd)`, 224 | `kbd.doc` 265–303 | 65 |
| `KbdFlushBuffer` | `(HKBD hkbd)`, 212 | `kbd.doc` 62–76 | 61 |
| `KbdGetStatus` | `(PKBDINFO pkbdinfo, HKBD hkbd)`, 222 | `kbd.doc` 223–260 | 64 |

**Tipos, estructuras y constantes que usa el subconjunto** (`bsesub.h` (32)):
- `HVIO` y `HKBD` son `unsigned long` (líneas 260 y 68). El handle de
  teclado «is always required to be zero» (líneas 63 a 65; `kbd.doc`, línea
  42: «Reserved, must be zero»). El de VIO «must be zero unless the caller
  is a Presentation Manager application» (`vio.doc`, por ejemplo líneas 3302
  a 3304).
- `VIOMODEINFO` (líneas 294 a 311): `cb`, `fbType`, `color`, `col`, `row`,
  `hres`, `vres`, `fmt_ID`, `attrib`, `resvd` («added field»), `buf_addr`,
  `buf_length`, `full_length`, `partial_length` y `ext_data_addr`. `vio.doc`
  (líneas 763 a 779) llama `resv` al campo que el encabezado llama `resvd`;
  solo difiere el nombre. Constantes `VGMT_*` (líneas 318 a 322) y
  `COLORS_*` (327 a 330).
- `KBDKEYINFO` (líneas 103 a 113): `ucUniChar`, `chChar` (`USHORT`),
  `chScan`, `fbStatus`, `fsState`, `VKey`, `bNlsShift`, `resv` y `time`.
  Constantes `IO_WAIT` 0, `IO_NOWAIT` 1, `IO_PEEK` 2 (líneas 75 a 77) y
  `KBDTRF_*` (93 a 97).
- `KBDINFO` (líneas 154 a 160): cinco `USHORT`; `kbd.doc` (línea 233) da
  `cb` = 10. Constantes `KBDSTF_*` (líneas 186 a 201).
- Códigos de retorno: 355 `ERROR_VIO_MODE`, 358 `ERROR_VIO_ROW`, 359
  `ERROR_VIO_COL`, 436 `ERROR_VIO_INVALID_HANDLE`, 438
  `ERROR_VIO_INVALID_LENGTH`, 375 `ERROR_KBD_INVALID_IOWAIT`, 376
  `ERROR_KBD_INVALID_LENGTH` y 439 `ERROR_KBD_INVALID_HANDLE` (secciones
  RETURNS de cada función en `vio.doc` y `kbd.doc`).
- Regla general de 32TEXT: «All 32 bit fields are now placed on 4 byte
  boundaries» (`bsesub.h` (32), líneas 22 y 23; `readme.32t`, líneas 83 a
  86). El encabezado no tiene `#pragma pack`. **Tamaños y offsets: sin fuente
  explícita.** Se pueden calcular desde la declaración y la alineación
  natural, pero ese cálculo no se presenta como dato de compatibilidad.

**Discrepancia dentro de 32TEXT.** `kbd.doc` declara `ULONG VKey` (líneas 30
y 281) y `bsesub.h` (32) declara `USHORT VKey` (línea 109). Con `ULONG` y
alineación natural, la estructura cambiaría de forma desde `VKey` en
adelante. Ninguna sonda de ArcaOS resuelve esto, porque la `KBDKEYINFO` de
16 bits no tiene `VKey` (`bsesub.h` (16), líneas 133 a 141). Es una de las
decisiones del final.

**ANSI.** `VioWrtTTY` «is the only video call affected by ANSI», y escribe
con el atributo que fija ANSI o con 7 (`vio.doc`, líneas 3325 a 3329). ANSI
está activado por omisión (`vio.doc`, línea 2276, en `VioSetAnsi`). Un
`VioWrtTTY` sin interpretación ANSI no cumpliría el contrato por omisión. La
spec no incluye `VioGetAnsi` ni `VioSetAnsi` (ordinales 8 y 36 de
`OS2CHAR2`; ordinales 3 y 5 de VIOCALLS). Esto también es una decisión.

## 2. Contrato de 16 bits

Firmas de `bsesub.h` (16). Todas son `APIRET16 APIENTRY16`, con
`APIENTRY16` = `_Far16 _Pascal` y `APIRET16` = `unsigned short` (`os2def.h`
del toolkit, líneas 48 y 56). `HVIO` y `HKBD` son `unsigned short` (líneas
394 y 100). Los ordinales salen de `os2286.lib` y coinciden con los de
`os2386.lib`. No se leyó ninguna DLL de ArcaOS; con dos bibliotecas de IBM
que coinciden, no parece necesario contrastar con ellas.

| Función | Firma de 16 bits (`bsesub.h` (16), líneas) | Módulo y ordinal |
| --- | --- | --- |
| `VioGetMode` | `(PVIOMODEINFO pvioModeInfo, HVIO hvio)`, 525–526 | VIOCALLS 21 |
| `VioGetCurPos` | `(PUSHORT pusRow, PUSHORT pusColumn, HVIO hvio)`, 460–462 | VIOCALLS 9 |
| `VioSetCurPos` | `(USHORT usRow, USHORT usColumn, HVIO hvio)`, 464–466 | VIOCALLS 15 |
| `VioWrtTTY` | `(PCH pch, USHORT cb, HVIO hvio)`, 618–620 | VIOCALLS 19 |
| `VioWrtCharStr` | `(PCH pchStr, USHORT cb, USHORT usRow, USHORT usColumn, HVIO hvio)`, 562–566 | VIOCALLS 13 |
| `VioWrtCellStr` | `(PCH pchCellStr, USHORT cb, USHORT usRow, USHORT usColumn, HVIO hvio)`, 556–560 | VIOCALLS 10 |
| `VioReadCellStr` | `(PCH pchCellStr, PUSHORT pcb, USHORT usRow, USHORT usColumn, HVIO hvio)`, 544–548 | VIOCALLS 24 |
| `VioScrollUp` | `(USHORT usTopRow, USHORT usLeftCol, USHORT usBotRow, USHORT usRightCol, USHORT cbLines, PBYTE pCell, HVIO hvio)`, 576–582 | VIOCALLS 7 |
| `KbdCharIn` | `(PKBDKEYINFO pkbci, USHORT fWait, HKBD hkbd)`, 149–151 | KBDCALLS 4 |
| `KbdPeek` | `(PKBDKEYINFO pkbci, HKBD hkbd)`, 153–154 | KBDCALLS 22 |
| `KbdFlushBuffer` | `(HKBD hkbd)`, 170 | KBDCALLS 13 |
| `KbdGetStatus` | `(PKBDINFO pkbdinfo, HKBD hdbd)`, 219–220 | KBDCALLS 10 |

Estructuras de 16 bits: `VIOMODEINFO` con `#pragma pack(1)` y sin `resvd`
(líneas 494 a 518); `KBDKEYINFO` con `#pragma pack(2)`, con `chChar` de un
byte y sin `ucUniChar` ni `VKey` (líneas 129 a 145); `KBDINFO` con los
mismos cinco `USHORT` que la de 32 bits (líneas 205 a 212).

## 3. Correspondencia entre 16 y 32 bits

Cambios comunes a las doce funciones (D-261, 3): convención `_Far16
_Pascal` a `_System`; retorno `APIRET16` a `APIRET`; handles de 16 a 32
bits; punteros de 16:16 a planos. `readme.32t` (líneas 76 a 90) resume los
cambios: `USHORT` a `ULONG`, alineación natural, nombres alargados y
retorno `APIRET`.

| Función | Cambio de forma que resuelve el shim |
| --- | --- |
| `VioGetMode` | `VIOMODEINFO` cambia de disposición: la de 32 bits agrega `resvd` antes de `buf_addr`. `cb` controla cuánto se devuelve (`vio.doc`, líneas 798 a 802), así que el shim traduce también `cb`. |
| `VioGetCurPos` | `PUSHORT` a `PULONG` en las dos salidas. |
| `VioSetCurPos` | `USHORT` a `ULONG`. |
| `VioWrtTTY` | `USHORT cb` a `ULONG`. |
| `VioWrtCharStr`, `VioWrtCellStr` | `USHORT` a `ULONG` en `cb`, fila y columna. |
| `VioReadCellStr` | `PUSHORT pcb` a `PULONG` (entrada y salida). |
| `VioScrollUp` | `USHORT` a `ULONG` en las cinco cifras; `pCell` igual. |
| `KbdCharIn` | `USHORT fWait` a `ULONG`. `KBDKEYINFO` cambia de contenido, no solo de forma: el shim debe reducir `chChar` de 16 a 8 bits y descartar `ucUniChar` y `VKey`. |
| `KbdPeek` | La misma conversión de `KBDKEYINFO`. |
| `KbdFlushBuffer` | Solo el handle. |
| `KbdGetStatus` | `KBDINFO` tiene los mismos campos en los dos encabezados; solo cambia el handle. |

**Funciones sin equivalente (D-261, 4).** Ninguna del subconjunto. Fuera de
él, comparando los nombres de `os2286.lib` con los de `os2char2.lib`
(teniendo en cuenta los alias de `bsesub.h` (32), como `VioScrollDn` y
`VioScrollDown`), no tienen equivalente: VIOCALLS 2 `VioGetPhysBuf`, 6
`VioDeRegister`, 29 `VioGetFont`, 33 `VioSetFont`, 45 `VioRegister`, 67
`VioGetPSAddress`, 70 `VioGlobalReg` y 71 a 76 (`XVioSetCAState`,
`XVioCheckCharType`, `XVioDestroyCA`, `XVioCreateCA`, `XVioGetCAState`);
KBDCALLS 1 `KbdSetCustXt`, 7 `KbdSynch`, 8 `KbdRegister`, 12
`KbdGetFocus`, 17 `KbdClose`, 18 `KbdFreeFocus`, 20 `KbdDeRegister`, 21
`KbdSetFgnd`, 23 `KbdOpen` y 25 `KbdSetHWID`. La lista coincide en lo
general con la de la Developer Connection que cita D-261 (4).

**Semántica que el shim no puede resolver sola.** `kbd.doc` (líneas 50 y 51)
dice que la `KbdCharIn` de 32 bits «returns a complete keystroke», a
diferencia de la de 1.x, «which only returned a single byte». D-261 (5) hace
ganar la semántica observada de 16 bits, «salvo los cambios que la
Developer Connection documenta». 32TEXT se distribuía a los miembros de la
Developer Connection (`readme.32t`, líneas 126 a 129), pero D-261 no dice si
su propia documentación cuenta como «la Developer Connection».

## 4. `DosWrite` al handle 1 frente a `VioWrtTTY`

**Documentado.**
- `VioWrtTTY` trata CR, LF, retroceso, tabulación y campana como órdenes; el
  retroceso no borra; las tabulaciones van a campos de 8; continúa en la
  línea siguiente y desplaza la pantalla al llegar al final; es la única
  llamada de video afectada por ANSI; usa el atributo de ANSI o 7.
  Fuentes: `vio.doc`, líneas 3319 a 3329 (32 bits), y *Control Program
  Guide and Reference* (`OS2DOC/cp/cp1.inf`, «VioWrtTTY - Remarks», nodo
  `toc:2740`; mismo texto para 16 bits). `vio.doc` agrega que los
  caracteres están en la página de códigos de VIO y que las secuencias ANSI
  se interpretan en ASCII (líneas 3331 y 3332).
- `DosWrite`: «DosWrite - Remarks» (`cp1.inf`, nodo `toc:2002`, leído
  completo, 2205 caracteres) no dice nada de la consola, de ANSI ni de los
  caracteres de control. En el MCP, las consultas «DosWrite VioWrtTTY ANSI»,
  «ANSI DosWrite», «ANSI escape sequences DosWrite standard output» y «ANSI
  extended screen and keyboard» (modo `words`, todo el corpus) no
  devolvieron nada. Es un negativo en ese alcance, no la prueba de que no
  exista documentación.
- Lo que os2sel4 hace hoy: `console` envía cada byte de `io.write` a COM1
  «sin traducción» (`servers/console/README.md`, D-62 y D-63). La sonda
  `CRLF` de S0 observó en ArcaOS que `DosWrite` a un archivo no traduce LF:
  escribió `a\nb` y leyó `61 0A 62`
  (`docs/investigacion/s0/2026-10-19/CRLF.TXT`). Eso no dice nada del
  handle 1 cuando es la pantalla.

**Lo que debe observar la sonda** (punto 5), en `DosWrite` al handle 1 y en
`VioWrtTTY`, caso por caso: CR solo, LF solo (si vuelve o no a la columna
0), CR LF, tabulación desde varias columnas, retroceso en la columna 0 y en
medio de la línea, campana (si deja una celda), un byte 0, la escritura en la
última columna y en la última celda de la pantalla, el desplazamiento al
final, las secuencias ANSI de atributo (`ESC[1;31m`), de posición
(`ESC[5;10H`) y de borrado (`ESC[2J`, `ESC[K`), con ANSI activado y
desactivado, y el atributo resultante de cada celda.

## 5. Diseño de la sonda de ArcaOS (sin compilar ni correr)

Nombre propuesto: `VIOKBD`, grupo K nuevo en `test/s0/`. Es un LX de 32
bits compilado con el Open Watcom del contenedor, como las demás sondas.
Llama a VIOCALLS y KBDCALLS de 16 bits con las declaraciones `_Far16
_Pascal` de los encabezados de Open Watcom (`$WATCOM/h/os2/bsesub.h`,
donde `VioWrtTTY` es `VIO16WRTTTY`); el compilador genera la transición.
Cada importación nueva necesita su fila en `docs/fuentes.md` antes de
compilar (las filas se proponen junto con el alcance).

Diferencias con las sondas actuales:
1. **La salida no puede ir al handle 1.** El handle 1 es el objeto
   observado. La sonda escribe sus líneas `S0 VIOKBD.<caso> …` en un
   archivo cuya ruta recibe como argumento, y `S0.CMD` la lanza sin
   redirigir la salida estándar. `s0.c` necesita una variante de salida a
   archivo.
2. **Se lee la pantalla con la propia API.** Cada caso empieza con un
   `VioScrollUp` de pantalla completa con una celda conocida, coloca el
   cursor, escribe, y después lee el resultado con `VioReadCellStr` (celdas
   y atributos de las filas tocadas) y `VioGetCurPos`. Así se comparan
   `DosWrite` y `VioWrtTTY` sobre los mismos bytes.
3. **Tipo de sesión.** Se corre en pantalla completa y en ventana, y la
   sonda registra el tipo de sesión; lo que difiera se informa por separado.

Casos:
- **Firma y contrato del subconjunto:** `VioGetMode` con `cb` de 2, de 12 y
  del tamaño completo (qué devuelve y qué `cb` deja); `VioGetCurPos` y
  `VioSetCurPos` dentro y fuera de rango (códigos 358 y 359);
  `VioWrtCharStr` y `VioWrtCellStr` que cruzan el final de línea y el final
  de pantalla; `VioReadCellStr` con un búfer impar y uno que pasa el final
  de pantalla (qué `cb` devuelve); `VioScrollUp` con 0 líneas, con valores
  mayores que el máximo y con un rectángulo interior; handle distinto de 0
  (código 436).
- **Punto 4:** la lista de bytes del punto 4, cada uno escrito con
  `DosWrite` al handle 1 y con `VioWrtTTY`, con ANSI activado y
  desactivado (`VioSetAnsi`, fuera del subconjunto pero necesaria para la
  observación).
- **Teclado sin intervención:** `KbdFlushBuffer`; `KbdCharIn` con
  `IO_NOWAIT` con el búfer vacío (código y contenido de `KBDKEYINFO`,
  rellena antes con un patrón); `KbdPeek` con el búfer vacío; `KbdGetStatus`
  con `cb` = 10 y con `cb` incorrecto (código 376); `KbdCharIn` con un
  `fWait` inválido (código 375).
- **Teclado con intervención (opcional, manual):** la sonda pide que se
  pulse una tecla de una lista corta (letra, Intro, flecha, F1, Alt+letra)
  y registra `KBDKEYINFO`. Se marca como observación manual.

Reglas de comparación (`reglas.txt`): no es dual en la etapa 1, porque
os2sel4 no tendrá la VIO de 16 bits hasta la etapa 2. En la etapa 2 sí lo
será: el mismo binario corre en os2sel4 (punto 11).

## 6. CON3216

Fuente secundaria (enmienda de D-04): página «The 32-bit Unicode Console
API for OS/2», versión 1.0.3, de Jonathan de Boyne Pollard
(`https://jdebp.uk/Softwares/conapi.html`, consultada el 13 de noviembre de
2026). No está en el corpus: una búsqueda por subcadena de `CON3216` en
`os2-library` no dio resultados, con un barrido incompleto de 50 000
pasajes.

- **Origen.** La página dice que el paquete trae «an implementation of
  those subsystems that is DLL entrypoint compatible with 32TEXT», en
  `CON3216.DLL`, con un `bsesub.h` de reemplazo y `CON3216.LIB`. Lo
  describe como inspirado en los subsistemas de 32 bits de OS/2 PPC. No
  menciona `OS2CHAR2` ni da ordinales.
- **Licencia.** La página no tiene sección de licencia. Su único texto legal
  es el copyright de 2000, 2001 y 2009 y un permiso para copiar **la página
  web**. Menciona «a freely distributable runtime-only package» (los DLL de
  ejecución, `CONRT.ZIP`). La documentación en línea a la que enlaza
  (`/Softwares/conapi/`) devolvió 404. No se encontró si se distribuye el
  código fuente.
- **Valor como referencia de la etapa 1.** Inferencia: puede servir para
  correr en ArcaOS un programa de 32 bits con el contrato de 32TEXT (D-266,
  4), si su paquete de ejecución permite usarlo así. No es una fuente de
  datos de compatibilidad: sus ordinales no se conocen y, aunque se
  conocieran, serían de terceros. Tampoco es una referencia de semántica
  independiente: sus autores declaran que corrigen el comportamiento de
  `KbdCharIn` de 32TEXT, así que se aparta de 32TEXT a propósito.
- **Lo que no se sabe.** Si «DLL entrypoint compatible» significa ordinales
  iguales a los de `os2char2.lib`; las condiciones de uso del paquete de
  ejecución; y si se puede descargar hoy.

## 7. Nombre y ordinales del módulo de 32 bits

Ordinales de `os2char2.lib` (`lib/os2char2.impdef.tsv`): VIO 1 a 55
(`VioAssociate` … `VioQueryFontsUni`), 59 `WinDefAVioWindowProc`, KBD 60 a
75 y 79 `KbdSetRate`, MOU 80 a 96 (falta el 89). Los del subconjunto están
en la tabla del punto 1. No hay huecos dentro del subconjunto. `readme.32t`,
líneas 116 a 121 («Shipping the DLL»): «You may reship os2char2.dll but you
may not use the name os2char2.dll. Any other name may be used. This is done
to prevent version conflicts when this dll is shipped with the system.» (La
spec cita las líneas 81 a 130; la sección está en las 116 a 121.)

- **Opción A, nombre propio (D-264 vigente).** Por ejemplo `CON32`, con
  ordinales propios. Los ordinales se registran en `docs/fuentes.md` como
  decisión de os2sel4. Sigue el readme. Costo: un programa compilado con
  `os2char2.lib` no carga en os2sel4, y el programa propio no carga en
  ArcaOS sin reenlazarlo contra otra biblioteca (CON3216 u `os2char2.dll`).
- **Opción B, `OS2CHAR2.DLL` con los ordinales de `os2char2.lib`.** Los
  programas de 32TEXT cargan sin cambios, y los ordinales tienen fuente de
  IBM. Costo: contradice el texto del readme y modifica D-264. El readme
  reserva el nombre para «when this dll is shipped with the system», es
  decir, para el sistema; os2sel4 es un sistema, no una aplicación que
  reenvía el DLL, así que la lectura es discutible, pero la decisión vigente
  la descartó.
- **Opción C, ordinales de 32TEXT con nombre propio.** Variante de A: nombre
  propio, pero con los mismos ordinales que `os2char2.lib`. Un programa de
  32TEXT carga cambiando solo el nombre del módulo en su tabla de
  importaciones, y los ordinales siguen teniendo fuente de IBM. No modifica
  D-264, que pide «nombre y ordinales propios»: la precisaría.

En las tres, el programa propio de la etapa 1 en ArcaOS necesita un DLL de
32 bits instalado; `os2char2.dll` no está en el corpus (solo su `.lib`).

## 8. COM1 sin romper las pruebas

Hoy, `console` escribe cada byte de `io.write` en COM1 sin traducción, y
varias pruebas comparan COM1 byte a byte; por ejemplo, `com1_lineas.py` (S7)
exige que, desde «S7 consola», el registro sea solo líneas completas
terminadas en CR LF, sin ningún otro byte. Cualquier secuencia ANSI en esas
imágenes rompería esa prueba.

- **Opción 1, flujo hasta la primera llamada de VIO o KBD.** El servidor
  empieza en modo flujo: `io.write` sigue enviando los bytes tal cual a
  COM1 y además los aplica al búfer de celdas. La primera llamada de VIO o
  KBD de la sesión pasa al modo pantalla: un redibujo completo y, desde
  ahí, toda salida, también la de `DosWrite`, se dibuja desde el búfer con
  ANSI, solo en las regiones cambiadas. Las imágenes actuales no llaman a
  VIO, así que su COM1 no cambia. Un solo búfer y un solo dueño (D-263).
- **Opción 2, siempre pantalla.** Todo se dibuja con ANSI desde el búfer, y
  las pruebas decodifican COM1 con un emulador de terminal propio. Es más
  uniforme, pero cambia todos los comprobadores, y `com1_lineas.py` deja de
  tener sentido como prueba byte a byte.
- **Opción 3, modo fijo por imagen** en `servers.toml`. Es simple, pero
  mantiene dos caminos de código y la imagen N4 no encaja en ninguno
  (`DosWrite` hoy y VIO cuando los programas lo usen).

Prueba de regresión para la opción 1: un comprobador nuevo compara COM1 de
las imágenes actuales (al menos S7, S6b, H5 y N4) con el COM1 del commit
anterior a H6, byte a byte, a partir del primer marcador de cada imagen
(antes está la salida del firmware). Además, los comprobadores actuales
corren sin cambios. Riesgo de la opción 1, inferido y no verificado: en
modo flujo, el búfer solo es fiel si el servidor interpreta los bytes como
el terminal (LF sin CR, ajuste en la columna 80, desplazamiento en la fila
25). El redibujo al pasar a modo pantalla lo corrige una vez.

## 9. Exportaciones de N4

Nombres desde `os2386.lib` (registros IMPDEF, biblioteca de IBM). Cada
ordinal aparece con cuatro alias (`DOS32XXX`, `DOSXXX`, `Dos32Xxx` y
`DosXxx`) que coinciden. Esto reemplaza, como fuente principal, las dos
fuentes secundarias de la fila de `hello.exe` de `docs/fuentes.md` y la
tabla de osFree usada en H5.

| Ordinal | Nombre | La necesita |
| --- | --- | --- |
| DOSCALLS 218 | `DosSetFileInfo` | wtouch |
| DOSCALLS 219 | `DosSetPathInfo` | wtouch |
| DOSCALLS 223 | `DosQueryPathInfo` | wdump, wtouch |
| DOSCALLS 224 | `DosQueryHType` | los tres |
| DOSCALLS 230 | `DosGetDateTime` | wtouch |
| DOSCALLS 254 | `DosResetBuffer` | los tres |
| DOSCALLS 259 | `DosDelete` | exe2bin |
| DOSCALLS 263 | `DosFindClose` | wtouch |
| DOSCALLS 264 | `DosFindFirst` | wtouch |
| DOSCALLS 265 | `DosFindNext` | wtouch |
| DOSCALLS 274 | `DosQueryCurrentDir` | wtouch |
| DOSCALLS 275 | `DosQueryCurrentDisk` | wtouch |
| DOSCALLS 279 | `DosQueryFileInfo` | wtouch |
| DOSCALLS 291 | `DosQueryCp` | wdump, wtouch |
| DOSCALLS 319 | `DosQueryModuleHandle` | los tres |
| DOSCALLS 321 | `DosQueryProcAddr` | los tres |
| DOSCALLS 348 | `DosQuerySysInfo` | los tres |
| DOSCALLS 357 | `DosUnwindException` | wdump |
| DOSCALLS 382 | `DosSetRelMaxFH` | los tres |
| NLS 5 | `DosQueryCtryInfo` | wtouch |
| NLS 6 | `DosQueryDBCSEnv` | wdump, wtouch |

La columna «La necesita» viene de `docs/revisiones/hito5-utilidad.md`. Según
ese informe, 224, 254, 291, 348 y NLS 6 ya figuran en `docs/fuentes.md`, y
todos los ordinales de esta tabla están fuera del mapa del hito 5.

Propuesta para la etapa 1 (decisión de alcance, no de compatibilidad):
- Módulos `VIOCALLS` y `KBDCALLS` con solo los ordinales del subconjunto
  (en la etapa 1, como entradas que devuelven el error provisional; las
  reales llegan en la etapa 2). Con eso, `exe2bin` y `wtouch` dejan de
  fallar por el módulo declarado.
- Las exportaciones que `wdump` y `exe2bin` necesitan para cargar: 223, 224,
  254, 259, 291, 319, 321, 348, 357, 382 y NLS 6. Cada una se implementa o
  se exporta como entrada que devuelve `ERROR_INVALID_FUNCTION` y se
  registra (D-23), según lo que muestre la corrida sin argumentos.
- Las de archivos de `wtouch` (218, 219, 230, 263 a 265, 274, 275, 279) y
  NLS 5 quedan para el hito 7, que trata los discos (D-260), salvo que la
  corrida de N4 muestre que `wtouch` las llama sin argumentos.

## 10. Programa propio y «Mapa de APIs del hito 6»

Propuesta, con el método de D-226:
1. `h6.exe`, LX de 32 bits con Open Watcom. Usa solo el subconjunto de 32
   bits por el módulo del punto 7, más `DosWrite` y `DosExit`. Escribe
   marcadores por `DosWrite` al handle 1 antes y después del modo pantalla,
   lee lo escrito con `VioReadCellStr` y `VioGetCurPos` y compara él mismo,
   y emite sus resultados por COM2 o por su código de salida.
2. La biblioteca de importación del módulo de 32 bits se genera con `wlib`
   desde la lista cerrada de ordinales (`++símbolo.MÓDULO..ordinal`), no se
   copia de `os2char2.lib`.
3. Volcado de importaciones de `h6.exe` con `scripts/dump-imports.sh`
   (método de D-39), filas de `docs/fuentes.md` según E7 y lista cerrada:
   el mapa del hito 6 es la unión de las importaciones de `h6.exe` y de las
   exportaciones del punto 9. Una importación adicional requiere decisión.
4. Corrida de referencia en ArcaOS: sobre CON3216, si se aprueba su uso
   (punto 6); si no, la etapa 1 se valida con pruebas propias y la sonda de
   16 bits (D-266, 4).

## 11. Pruebas de la etapa 2

1. **Programa LX de 32 bits que llama a la VIO de 16 bits.** La propia sonda
   `VIOKBD` del punto 5: un LX de 32 bits que Open Watcom compila con
   llamadas `_Far16 _Pascal` a VIOCALLS y KBDCALLS. Corre en ArcaOS y en
   os2sel4, y se compara con las reglas de `reglas.txt`. Antes hay que
   volcar sus fixups: deben aparecer orígenes de 16:16, que hoy D-69
   rechaza. Qué código de transición genera Open Watcom no se revisó.
2. **Prueba controlada del ABI segmentado.** Un programa de prueba que llama
   a una entrada de 16 bits con búferes rodeados de canarios, uno de ellos
   colocado de modo que cruce un límite de 64 KB. Un servidor de prueba que
   registra los argumentos que le llegan comprueba el orden de Pascal, la
   limpieza de la pila por la función llamada, la conversión de cada
   puntero de 16:16 a plano, los selectores al volver y que los canarios no
   cambien. El cruce de 64 KB se elige porque el propio IBM documenta un
   límite de su capa de thunks en ese borde («these messages cannot span 64k
   boundaries due to the current design of the thunk layer»; `cp1.inf`,
   «DosWrite - Remarks», nodo `toc:2002`). Qué registros preserva la
   convención `_Far16 _Pascal`: sin fuente en el corpus consultado.

Ninguna exige un cargador NE.

## Discrepancias y correcciones encontradas

- `KBDKEYINFO.VKey`: `ULONG` en `kbd.doc` (líneas 30 y 281) y `USHORT` en
  `bsesub.h` (32) (línea 109). Pide decisión.
- La spec cita «`readme.32t`, líneas 81 a 130, “Shipping the DLL”». La
  sección está en las líneas 116 a 121. Se corrige al completar la spec.
- `readme.32t` se nombra a sí mismo `readme.t32` (línea 26).
- `VIOMODEINFO`: el campo agregado se llama `resv` en `vio.doc` (línea 773)
  y `resvd` en `bsesub.h` (32) (línea 305).
- OS/2 PPC (D-186): no se encontró discrepancia nueva. *A First Look*,
  sección 4.3.4.1 (impresas 101 y 102, físicas 123 y 124), confirma lo que
  ya citan D-261 y D-263: «32-bit versions of most of the OS/2 1.x VIO
  calls», sin compatibilidad binaria con las de 16 bits, y OS2CHAR con «a
  per session logical video buffer». El nombre de los módulos de 32 bits de
  PPC sigue sin fuente. Una búsqueda por subcadena de `OS2CHAR` en todo el
  corpus (barrido incompleto) solo halló, además, «OS2CHAR.DLL Trace Events»
  en SG24-4642 (`OS2DOC/kernel/SG244642.PDF`, física 10), un manual de x86;
  no se siguió.

## Lo que no se sabe

- El tamaño y los offsets de las estructuras de 32 bits, salvo `KBDINFO`
  (`cb` = 10 en `kbd.doc`).
- La interpretación de los caracteres de control y de ANSI por `DosWrite`
  al handle 1 en OS/2: no está documentada en lo consultado y la observa la
  sonda.
- La licencia de uso de CON3216 y si sus ordinales son los de 32TEXT.
- Qué código de transición de 16 bits genera Open Watcom para `_Far16
  _Pascal`, y qué registros preserva esa convención.
