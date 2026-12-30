Mapa DLL.ordinal → servicio o constante, en TOML (S2; enmiendas S8 y S6b; D-30, D-42, D-43).

- `doscalls.toml`, `nls.toml`: una entrada `[[export]]` por ordinal, con
  `kind` `remote` (despachada por el monitor), `local` (resuelta en la DLL
  del invitado), `const` (constante absoluta, D-42), `private` o
  `provisional`.
- `viocalls.toml`, `kbdcalls.toml` (Spec H6b, R6; D-274, D-279): las
  catorce entradas de 16 bits del subconjunto, con los ordinales de
  `os2286.lib`, como shims de las mismas operaciones de `text` que
  `TEXT32`. `[dll]` lleva `convention = "pascal16"`. En un mapa
  `pascal16`, todas las entradas son `remote` y sus parámetros son `u16` o
  `ptr16`, en el orden de la firma: el primero queda en la dirección más
  alta del marco. Un `ptr16` es un puntero 16:16. El monitor lo convierte
  con el descriptor de la LDT, y su rango debe caber en el segmento. Un
  `ptr16` de 2 bytes hacia un campo que no es `bytes` es un `USHORT`. Una
  salida `USHORT` exige `range_error`, con `range_max` 0xFFFF por omisión.
  Un `ptr16` `inout` de 2 bytes puede dar el tamaño de otro (E4). Las
  estructuras de 16 bits son del propio archivo. `on_error` y `special` no
  se admiten. `on_bad_pointer = "exception"` es provisional (D-279, 2).
- `provisional` (Spec H6, R2; decisión 5 de H6): solo `ordinal`, `name`,
  `kind` y `source`. La DLL del invitado la exporta con un stub igual al de
  una `remote`, pero el monitor no la despacha: la llamada sigue el camino
  de D-23, devuelve `ERROR_INVALID_FUNCTION` y registra
  `monitor: VMCALL desconocido eax=… eip=… <DLL>.<ordinal>`. Son las 16
  entradas de N4 que os2sel4 no implementa (fila «Exportaciones de N4» de
  `docs/fuentes.md`).
- `private` (S6b): ordinal del rango `0xFF00`–`0xFFFF`, despachado como
  `remote` pero sin exportar (`stubgen` no lo agrega a `<dll>_exports.lnk`).
  Es el protocolo entre el servidor OS/2 y el trampolín de DOSCALLS
  (`0xFFF0` → `os2proc.start_fail`, `0xFFF1` → `os2proc.start_done`); el
  cargador rechaza toda importación de ese rango. `stubgen` rechaza un
  ordinal privado fuera del rango y uno de otra clase dentro de él.
- `errors.toml`: APIRET con su fuente y la traducción por omisión de los
  estados neutros (D-128).
- Desde ST (D-191): `scale` en un parámetro u32 lo multiplica hacia `u64` o
  `duration` (un u32 solo llega a `duration` con `scale`; el producto siempre
  cabe en 64 bits), y el destino reservado `monitor.yield` en `special` es una
  acción local del monitor, sin IPC, que devuelve 0.
- Desde la enmienda E1 de ST (D-215): `convert` en un parámetro aplica una
  conversión reservada del monitor, de una tabla cerrada de `stubgen` (hoy
  solo `monitor.tick_deadline`, de u32 a `instant`; sin `scale` ni tablas).
  `DosSleep` (229) va a `time.wait_until` con el vencimiento en el primer tic
  de la cuadrícula estrictamente posterior a `ahora + msec`, calculado una vez
  por solicitud; si el reloj falla o el cálculo desborda, es un error interno
  (D-92). `DosSleep(0)` → `monitor.yield`.
- Desde la Spec S12 (R4): la conversión `monitor.file_name` va de un
  parámetro `addr` a un campo `bytes` del mensaje (sin `window` ni
  `fragment`). El monitor lee la cadena del invitado y la convierte con
  `lib/os2name` en el nombre canónico de `files`. El gancho devuelve un
  motivo: `OK`, `FALLA` (no se puede leer la cadena: se aplica
  `on_bad_pointer`) o uno de `VACIO`, `UNIDAD`, `RUTA`, `COMODIN`,
  `CARACTER` y `LARGO`, cuyo APIRET declara el parámetro en
  `convert_errors` (D-129); `stubgen` exige uno para cada motivo. El gancho
  se declara en `gen_dispatch.h` solo si el mapa usa la conversión.
- Desde la Spec S12 (R4; D-256): `fixed_server = { campo = "servidor" }` en
  una entrada llena una entrada `u32` de la operación con el id del
  servidor (el dueño de `DosOpen`), sin parámetro del invitado. El campo no
  puede estar enlazado también con `to`. Si el `servers.toml` de una imagen no tiene
  ese servidor, el monitor de esa imagen no despacha la entrada: la trata
  como un ordinal desconocido (D-23). El gancho de la conversión se declara
  igual.
- Desde la Spec S12 (R4): una tabla `values` en un `u32` sin `to` solo
  comprueba el valor; uno sin fila da el APIRET de `else` (`peaop2` de
  `DosOpen` debe ser nulo). Esas comprobaciones y las tablas de entrada van
  antes de la conversión a bytes, porque ArcaOS rechaza los modos de
  `DosOpen` antes de mirar el nombre. Un campo `handle` de salida llega al
  invitado como su índice (D-124), sin tabla ni `range_error`.
- Desde la Spec S12 (R5; precisión de D-128): `on_error = { value = <v>,
  status = [<APIRET>, ...] }` en una salida escalar de 4 bytes. Si el APIRET
  resultante está en la lista, sea cual sea el camino que lo produjo, el
  monitor escribe `<v>` en esa salida y no escribe ninguna otra. Con otro
  APIRET rige D-128 y no se escribe. La lista es obligatoria y `stubgen`
  exige que cada APIRET sea alcanzable desde la entrada. Solo se admite en
  una operación de `core/` con respuesta, y si ninguna otra salida de la
  entrada puede dar un APIRET después de escribirse ni se escribe por trozos
  de la ventana. El despacho generado es la función de la entrada con el
  sufijo `_cuerpo` más una envoltura que aplica la lista. Se usa solo con lo
  observado en ArcaOS: `pcbActual` de `DosWrite` con 5 y `phf` de `DosOpen`
  con 5, 12 y 110 (fila «Salidas con un valor fijo en un error» de
  `docs/fuentes.md`).
- `DosOpen` (273, S12 R4) → `objects.open` con `files` como dueño fijo;
  las tablas, los motivos del nombre y los estados son los de la fila
  «Errores de DosOpen» de `docs/fuentes.md`.
- `DosRead` (281, S12 R4) → `io.read` por la ventana de transferencia, en
  trozos; `NOT_SUPPORTED` → 1 e `IO_ERROR` → 26, provisionales.
  `DosSetFilePtr` traduce `INVALID_REQUEST` (método inválido sobre un
  archivo) → 1 (precisión de D-128 del 11 de noviembre de 2026).
- `text32.toml` (Spec H6, R7; D-268): `TEXT32.DLL`, id 5, con las catorce
  funciones de 32 bits del subconjunto sobre el servicio `text`, con los
  ordinales de `os2char2.lib`. Cada función comprueba primero que su
  handle sea 0 (436 en VIO, 439 en KBD). Los valores que solo R8 puede
  confirmar sobre `os2char2.dll` están en la fila «Valores provisionales
  de `TEXT32`» de `docs/fuentes.md`. `scripts/guest.sh` arma la DLL y sus
  dos bibliotecas de importación, `TEXT32.LIB` y `OS2CHAR2.LIB`, con
  `tools/implib/implib.py`.
- Desde la Spec H6 (R7), extensiones aprobadas en la detención de R7
  (`docs/investigacion/h6/2026-11-15/r7/README.md`):
  - **E1.** `[[struct]]` en un archivo del mapa: `name`, `size`, `source`
    y `fields`. Cada campo tiene `name`, `offset` y `type` (`u8`, `u16` o
    `u32`) y toma su valor de una salida `u32` de la operación (`from`) o
    de una constante (`value`). Un campo `from` puede llevar una tabla
    `values` con `else = "INTERNAL"`. Reducir a `u8` o `u16` sin tabla
    exige `range_error = "INTERNAL"`. Un `ptr` lleva `struct = "<nombre>"`
    en lugar de `size`, solo con una operación de `core/` con respuesta.
    El monitor arma la estructura en little-endian y la escribe solo con
    `OK` (D-128).
    Since Spec SG, R3, a `[[struct]]` can also be an input: each field has
    `to`, the input of the operation that takes it, `type` may be `u64`, and
    the `ptr` is `in`. The monitor reads the whole structure before the
    request. A structure is an input or an output, and never both.
  - **E2.** `length = { field, rule, source, … }` en la estructura: el
    primer campo, `u16` o `u32`, es la longitud que da y recibe el
    llamador, y el `ptr` es `inout`. La regla `truncate` (con `over`) es
    la de `VioGetMode`; `minimum` (con `error`), la de `KbdGetStatus`.
    Solo se valida y escribe lo que la regla elige.
  - **E3.** `absent = { when = "<salida>", write = { <campo> = <valor> } }`
    en el `ptr`: si la salida vale 0, el monitor escribe solo esos campos.
  - **E4.** `size` puede nombrar un `ptr` `inout` de 4 bytes sin `to`: el
    monitor lee su valor antes que los demás punteros y después escribe en
    él su `from` (`pcb` de `VioReadCellStr`).
  - **E5.** `truncate = { source = "…" }` en un `ptr` de entrada sin
    `fragment`: una longitud mayor que el máximo del campo envía solo los
    primeros bytes, en lugar de devolver 87. Solo lo usan `VioWrtCharStr` y
    `VioWrtCellStr`, que recortan al final de la pantalla.
