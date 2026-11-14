Mapa DLL.ordinal → servicio o constante, en TOML (S2; enmiendas S8 y S6b; D-30, D-42, D-43).

- `doscalls.toml`, `nls.toml`: una entrada `[[export]]` por ordinal, con
  `kind` `remote` (despachada por el monitor), `local` (resuelta en la DLL
  del invitado), `const` (constante absoluta, D-42), `private` o
  `provisional`.
- `viocalls.toml`, `kbdcalls.toml` (Spec H6, R2; decisión 4 de H6): los
  módulos existen sin exportaciones, para que cargue un programa que solo
  los declara. Sus ordinales de 16 bits llegan en la etapa 2.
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
