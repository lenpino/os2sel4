# Propuesta de extensiones de `stubgen` para `TEXT32` (Spec H6, R7; detención)

La sección «Modelo» de la spec dice: «Si una estructura de salida no se
puede expresar con lo que hoy admite `stubgen`, detente y propón la
extensión (D-32)». Este informe compara las catorce funciones con lo que
`stubgen` admite hoy y propone lo que falta. No cambia `stubgen`, la IDL ni
el mapa: eso se hace cuando se apruebe.

Fuentes: firmas de `os2powerpc/bsesub.h` (fila «Firmas de 32 bits del
subconjunto» de `docs/fuentes.md`); estructuras de las filas
«`VIOMODEINFO` de 32 bits», «`KBDKEYINFO` de 32 bits» y «`KBDINFO` de 32
bits»; contrato observado en «Lo observado en R1» de la spec.

## 1. Lo que ya se expresa

Nueve funciones se escriben con lo que `stubgen` admite hoy. El handle se
comprueba con una tabla `values` sin `to` (S12, R4): `[[0, 0]]`, y
cualquier otro valor da 436 (`ERROR_VIO_INVALID_HANDLE`) o 439
(`ERROR_KBD_INVALID_HANDLE`).

| Función | Operación | Cómo |
| --- | --- | --- |
| `VioGetCurPos` | `cursor_get` | dos `ptr` de salida de 4 bytes desde `row` y `col` |
| `VioSetCurPos` | `cursor_set` | dos `u32`; `INVALID_ROW` y `INVALID_COLUMN` se traducen por omisión a 358 y 359 (decisión A de R5) |
| `VioWrtTTY` | `tty` | como `DosWrite`: `ptr` de entrada por la ventana, en trozos |
| `VioWrtCharStr`, `VioWrtCellStr` | `write_chars`, `write_cells` | `ptr` de entrada por la ventana; ver la extensión E5 |
| `VioScrollUp` | `scroll_up` | cinco `u32` y `pCell` como `ptr` de entrada de 2 bytes hacia `cell` |
| `VioGetAnsi` | `ansi_get` | `ptr` de salida de 4 bytes desde `on` |
| `VioSetAnsi` | `ansi_set` | tabla de entrada `[[0, 0], [1, 1]]`; otro valor da 421 (`ERROR_VIO_INVALID_PARMS`, `vio.doc`, línea 2268) |
| `KbdFlushBuffer` | `key_flush` | solo el handle |

## 2. Lo que no se expresa

| Función | Lo que falta |
| --- | --- |
| `VioGetMode` | Una estructura de salida de 36 bytes con campos de 1, 2 y 4 bytes, constantes y valores derivados de las dimensiones. Su primer campo, `cb`, se lee antes de escribir y decide cuántos bytes se escriben. |
| `VioReadCellStr` | `pcb` es a la vez la longitud del búfer y la salida con la longitud leída. Hoy `size` solo nombra un parámetro `u32`. |
| `KbdCharIn` | La estructura `KBDKEYINFO`. Sin tecla, solo se escribe `fbStatus` = 0. `Flag` = 2 es «devolver la tecla sin retirarla» (`kbd.doc` de PPC, líneas 35 a 39), que hoy hace otra operación. |
| `KbdPeek` | La estructura `KBDKEYINFO` y la escritura de solo `fbStatus` sin tecla. |
| `KbdGetStatus` | La estructura `KBDINFO`, con `cb` de entrada y salida: menor que 10 da 376 y no escribe; 10 o más escribe 10 bytes y deja `cb` en 10. |

## 3. Extensiones propuestas de `stubgen`

Todas son declarativas. El código que lee y escribe la memoria del invitado
sigue generado (D-32), y ninguna mete lógica de OS/2 en el servidor (A1).

- **E1. Estructuras.** Una tabla `[[struct]]` en el mapa, con `name`,
  `size`, `source` y una lista de campos. Cada campo tiene `name`,
  `offset` y `type` (`u8`, `u16` o `u32`) y una de dos fuentes: `from`, una
  salida de la operación, o `value`, una constante. Un campo `from` admite
  una tabla `values` de salida, como un parámetro de hoy. Reducir de `u32` a
  `u8` o `u16` exige `range_error`, como hoy reducir de 64 a 32 bits. Un
  parámetro `ptr` lleva `struct = "<nombre>"` en lugar de `size`.
  `stubgen` comprueba que los campos no se solapen, que quepan en `size` y
  que cada salida de la operación esté enlazada una sola vez.
- **E2. Longitud en el primer campo.** `length = { field = "cb", rule =
  ... }` en la estructura. El monitor lee `cb` antes de la petición y lo
  escribe al final. Dos reglas cerradas, cada una con su fuente:
  - `truncate` (`VioGetMode`): con `cb` menor que el ancho del propio campo
    no escribe nada y deja `cb`; con `cb` = 2 escribe solo el tamaño en
    `cb`; hasta el tamaño, redondea hacia abajo al final del último campo
    completo y escribe esos bytes; por encima del tamaño usa el valor de
    `over`. Es la tabla del barrido de «Lo observado en R1», aplicada a los
    campos de 32 bits como dice la spec.
  - `minimum` (`KbdGetStatus`): con `cb` menor que el tamaño devuelve el
    APIRET de `error` (376, `ERROR_KBD_INVALID_LENGTH`) y no escribe nada;
    si no, escribe la estructura entera y deja `cb` igual al tamaño.

  Solo se comprueban y escriben los bytes que la regla elige. Así, un
  `cb` = 4 sobre un búfer de 4 bytes no da un puntero inválido.
- **E3. Escritura sin dato.** `absent = { when = "present", write = {
  fbStatus = 0 } }` en el parámetro: si la salida `present` es 0, el
  monitor escribe solo esos campos con esos valores. La salida `present` no
  se copia a ningún campo.
- **E4. `size` desde un `ptr` de entrada y salida.** `size` puede nombrar
  un `ptr` `inout` de 4 bytes. El monitor lee su valor, lo usa como
  longitud y después escribe en él la salida de su `from`. En
  `VioReadCellStr`, `pcb` lleva `from = "n"`. La capacidad ya se recorta a
  la ventana en el despacho actual, así que un `*pcb` mayor que 16 384 no
  da error.
- **E5. Recorte de una entrada a su máximo.** `truncate = true` en un `ptr`
  de entrada sin `fragment`: una longitud mayor que el `max` del campo
  envía solo los primeros `max` bytes, en lugar de responder 87
  (`ERROR_INVALID_PARAMETER`). Es exacto en `VioWrtCharStr` y
  `VioWrtCellStr`. Esas funciones recortan al final de la pantalla («Lo
  observado en R1»), y la pantalla entera, 4000 bytes, cabe en los
  16 384 de la ventana. `console.c` ya lo comprueba con un
  `_Static_assert`. `stubgen` solo admite `truncate` donde el mapa cita la
  fuente del recorte.

## 4. Cambios propuestos en la IDL `text`

- **`mode`** agrega tres salidas: `buf_bytes` (filas × columnas × 2),
  `width_px` y `height_px`. Las calcula `lib/textses` desde sus constantes,
  con una celda de 8 × 16 píxeles definida una sola vez. Así `VioGetMode`
  obtiene `hres` 640, `vres` 400 y las longitudes 4000 sin que el mapa
  repita las dimensiones (D-266) ni `stubgen` haga aritmética.
- **`key_read`** cambia `wait` por `how`: 0 sin espera, 1 con espera, 2 sin
  retirar la tecla. `KbdCharIn` traduce `Flag` con la tabla `[[0, 1],
  [1, 0], [2, 2]]`; otro valor da 375 (`ERROR_KBD_INVALID_IOWAIT`). `Flag`
  = 2 no espera. `key_peek` queda para `KbdPeek`.
- **`key_read` y `key_peek`** agregan la salida `unicode`: el punto de
  código Unicode de la tecla, 0 en una flecha o una tecla de función. Para
  las teclas de la decisión 7 es el mismo valor que `character`.

## 5. Las tres estructuras con las extensiones

**`VIOMODEINFO`** (36 bytes, `length` `truncate`, `over` = 12):

| Campo | Offset | Tipo | Fuente |
| --- | --- | --- | --- |
| `cb` | 0 | `u16` | regla E2 |
| `fbType` | 2 | `u8` | 1 |
| `color` | 3 | `u8` | 4 |
| `col` | 4 | `u16` | `cols` |
| `row` | 6 | `u16` | `rows` |
| `hres` | 8 | `u16` | `width_px` |
| `vres` | 10 | `u16` | `height_px` |
| `fmt_ID` | 12 | `u8` | 0 |
| `attrib` | 13 | `u8` | 1 |
| `resvd` | 14 | `u16` | 0, provisional |
| `buf_addr` | 16 | `u32` | 0xB8000, provisional |
| `buf_length`, `full_length`, `partial_length` | 20, 24, 28 | `u32` | `buf_bytes` |
| `ext_data_addr` | 32 | `u32` | 0 |

Los valores 1, 4, 0, 1, 0xB8000 y 0 son los observados en ventana en
`docs/investigacion/s0/2026-11-14b/VIOKBD-VENTANA.TXT`, línea 32.

**`KBDKEYINFO`** (16 bytes; `absent` con `fbStatus` = 0):

| Campo | Offset | Tipo | Fuente |
| --- | --- | --- | --- |
| `ucUniChar` | 0 | `u16` | `unicode` |
| `chChar` | 2 | `u16` | `character` |
| `chScan` | 4 | `u8` | `scan` |
| `fbStatus` | 5 | `u8` | `ext` con la tabla `[[0x40, 0], [0x42, 1]]` |
| `fsState` | 6 | `u16` | `state` |
| `VKey` | 8 | `u16` | 0, provisional |
| `bNlsShift` | 10 | `u8` | 0 |
| `resv` | 11 | `u8` | 0 |
| `time` | 12 | `u32` | `ms` |

**`KBDINFO`** (10 bytes, `length` `minimum` con 376): `cb` por la regla
E2; `fsMask` 0x0009, `chTurnAround` 0x000D y `fsInterim` 0, observados;
`fsState` desde `key_status.state`.

## 6. Lo verificado, lo inferido y lo que no sé

- **Verificado:**
  - `KbdCharIn` documenta tres valores de `Flag`, y el 2 devuelve la tecla
    sin retirarla (`os2powerpc/kbd.doc`, líneas 35 a 39). `IO_PEEK` vale 2
    en `os2powerpc/bsesub.h`, línea 77.
  - Los nombres y valores de 375, 376, 421, 436 y 439 están en `bseerr.h`
    del Toolkit 4.5, líneas 494, 495, 545, 560 y 563. Las filas de
    `docs/fuentes.md` y las entradas de `api/errors.toml` se agregan al
    implementar.
  - El despacho actual recorta la capacidad de una salida por la ventana a
    16 384 bytes, pero responde 87 a una entrada sin `fragment` más larga
    que su `max` (`tools/stubgen/gen_c.py`, líneas 705 a 717).
  - El despacho actual valida los punteros antes de las tablas de
    comprobación. Con un handle distinto de 0 y un puntero inválido, gana
    el puntero.
- **Inferido:** las extensiones E1 a E5 bastan para las catorce funciones.
  Ninguna de ellas necesita código escrito a mano en el monitor ni en la
  DLL del invitado.
- **No sé:**
  - Si OS/2 comprueba el handle antes que los punteros. Lo observado en
    R1 usó punteros válidos.
  - Qué hace `os2char2.dll` con un puntero inválido. `on_bad_pointer` no
    tiene observación para VIO ni KBD.
  - `ucUniChar` de una tecla extendida, `VKey`, `resvd` y la regla de
    `cb` mayor que 36 en `VioGetMode`. La spec deja los tres primeros y la
    regla de `cb` para R8, sobre `os2char2.dll` (D-270).
  - `kbd.doc` de PPC dice que con el bit 0 de `fbStatus` encendido el
    carácter es 0 o 0xE0 (líneas 53 y 54). Lo observado en ArcaOS da
    0x42, con el bit 1, en las teclas extendidas, y el encabezado de 32
    bits llama `KBDTRF_NOT_A_CHAR` a 0x02 (línea 94). Sigo lo observado y
    el encabezado (D-267 y D-269).

## Decisiones pedidas

1. **Extensiones E1 a E5.** Recomiendo aprobarlas tal cual: son el mínimo
   para expresar las tres estructuras y las dos longitudes sin escribir
   marshalling a mano.
2. **Cambios de la IDL `text`** (sección 4). Recomiendo aprobarlos. La
   alternativa a `width_px`, `height_px` y `buf_bytes` es escribir 640,
   400 y 4000 como constantes en el mapa, lo que repite las dimensiones de
   D-266. La alternativa a `how` es extender `special` para que elija otra
   operación con salidas, lo que complica `stubgen` más que un valor nuevo.
3. **Valores provisionales hasta R8.** Recomiendo `VKey` 0, `resvd` 0,
   `ucUniChar` 0 en una tecla extendida, `buf_addr` 0xB8000 y `over` = 12
   en `VioGetMode`. Siguen lo observado en 16 bits o la regla general de la
   ventana, y R8 los confirma o corrige sobre `os2char2.dll`.
4. **`on_bad_pointer` de `TEXT32`.** Recomiendo `exception`, provisional,
   como `DosWrite` y `DosQuerySysInfo` (D-172), porque un puntero inválido
   en una estructura de salida es un error de programa. La alternativa es
   `error` con 487 (`ERROR_INVALID_ADDRESS`, D-51).

Cuando se aprueben, implemento las extensiones con sus pruebas de
`stubgen`, el mapa `api/text32.toml`, las filas de fuentes y las dos
bibliotecas de importación con `wlib`, y cierro R7.

## Respuesta a la detención

- E1 a E5 aprobadas. E5 se limita a `VioWrtCharStr` y `VioWrtCellStr`;
  `VioWrtTTY` sigue troceándose.
- IDL `text`: `buf_bytes`, `how` y `unicode` aprobados. `width_px` y
  `height_px` no: 640 y 400 son valores observados de OS/2 y van en el mapa
  como constantes, con su fila de fuentes (D-263, regla A1).
- Valores provisionales aprobados. La spec los registra como lista
  explícita que R8 confirma sobre `os2char2.dll`.
- Puntero inválido: excepción, provisional.
- `fbStatus`: sigue lo observado y el nombre del encabezado.

La implementación está en el commit «H6 R7: cierre».
