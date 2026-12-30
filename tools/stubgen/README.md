Generador de stubs en Python, solo en build; su salida va a out/gen/ (S2; enmienda S8; D-31, D-32).

- `stubgen.py --idl idl [--idl dir ...] --api api [--servers archivo]
  [--out out/gen]`: valida las entradas y, con `--out`, genera el código. De
  cada `--idl` se leen `core/` y `os2/` (D-130); varias se combinan (enmienda
  S3, E6). Sin `--servers` se usa el `servers.toml` de la primera. Ante un
  error escribe `archivo:clave: motivo` y termina con código 1.
- `[limits]` no tiene valores por omisión (D-245, 8): cada constante se
  escribe una sola vez, en `[limits]` de `idl/servers.toml`, y todas sus
  claves son obligatorias. Un archivo de `--servers` sin `[limits]` las toma
  del `servers.toml` de la primera `--idl`; así compilan las imágenes de
  prueba de `scripts/build.sh`, y `test/host/test_limites.py` falla si una
  compila con un valor distinto. `modelo.py` conserva solo los rangos
  válidos. Las IDL de ejemplo de `test/host/` escriben su propio `[limits]`
  completo.
- `gen_c.py`: tipos y estados (`include/os_tipos.h`, D-127 y D-128),
  interfaces, despacho con traducción declarativa (D-129), demultiplexores
  (uno por implementador en los protocolos, D-125), stubs cliente, llamada
  enrutada (`client/gen_route.c`, D-123) y constantes; disposición del
  CSpace (`include/gen_cspace.h`) y tabla de arranque de la root task
  (`roottask/gen_boot_table.c/.h`) (enmienda S3, E3 a E5), con la lista
  `startup` y el entorno `startup_env` de la personalidad (S6b). El rango de
  ordinales privados va en `loader/gen_constants.h`
  (`GEN_PRIVATE_ORDINAL_FIRST` y `_LAST`).
  La función que un servidor implementa para una operación de `core/` se
  llama `kal42_ipc_<servicio>_<op>` (Spec SK, R1; D-214), también en las IDL
  de prueba; las de `os2/` conservan `<servicio>_<op>`. El cliente
  (`gen_<servicio>_<op>`), `_defer`/`_reply` y el demultiplexor no cambian.
- `gen_guest.py`: stubs del invitado y exportaciones de wlink (R3). Las
  entradas `private` (S6b) tienen stub pero no se exportan. Las
  `provisional` (Spec H6, R2) tienen stub y se exportan, pero no entran en
  el despacho del monitor (D-23); `gen_dispatch` genera además
  `gen_dll_name`, que el monitor usa para nombrar la DLL y el ordinal en la
  línea de D-23.
- Desde la Spec H6 (R7): estructuras del mapa (`[[struct]]`, E1), su longitud
  en el primer campo (`length`, E2), la escritura sin dato (`absent`, E3),
  `size` desde un `ptr` `inout` (E4) y el recorte de una entrada a su máximo
  (`truncate`, E5); el detalle está en `api/README.md`. `gen_c.py` genera
  `validar_struct` antes de la petición y `escribir_struct` después, con
  `gen_le_get` y `gen_le_put`. Since Spec SG, R3, a structure whose fields have
  `to` is an input (`tests/test_sg.py`). Pruebas en `tests/test_text32.py` y, sobre el
  despacho compilado, en `test/host/test_text32.c`.
- Desde la Spec H6b (R6; D-274, D-279): mapas de 16 bits con `convention =
  "pascal16"` en `[dll]`, tipos `u16` y `ptr16`, y escalares de 2 bytes
  detrás de un `ptr16` (`USHORT`). `gen_guest.py` genera para ellos shims
  USE16 (`mov eax`, `vmcall` y `retf n`, con `n` desde la firma).
  `gen_c.py` lee los argumentos del marco en orden `_Pascal`, convierte
  cada `ptr16` con el gancho `gen_monitor_ptr16` y comprueba cada rango
  contra su segmento con `gen_ptr16_ok`. Genera además `gen_id16`, la
  máscara de los ids de DLL de 16 bits, y `gen_frame16`, el `n` de cada
  entrada. El resto del despacho es el de 32 bits. Pruebas en
  `tests/test_h6b.py` y, sobre el despacho compilado, en
  `test/host/test_viokbd16.c`.
- `modelo.py`: carga y validación de `idl/servers.toml`, la IDL, los estados,
  el mapa y `api/errors.toml` (R1, E2 y enmiendas S8 y S6b). Desde S10 (R6b;
  D-237), una exportación remota o privada con `on_bad_pointer = "error"`
  puede declarar `bad_pointer_error`, el nombre del APIRET que devuelve un
  puntero inválido en lugar de `ERROR_INVALID_ADDRESS` (D-51): `DosQueryMem`
  da 87.
- `tests/`: pruebas en Python (`python3 -m unittest discover -s tools/stubgen/tests`).
  `test_esquema.py`, `test_tipos.py` y `test_determinismo.py` usan entradas
  propias o la IDL de ejemplo de `test/host/ejemplo/`; `test_contenido.py` y
  `test_dll_prueba.py`, la IDL y el mapa reales; `test_sk.py`, los nombres de
  las implementaciones (Spec SK, R1).
- `scripts/stubgen.sh` genera `out/gen/` y enlaza el `DOSCALLS.DLL` de prueba en
  `out/test-dll/` (no se versiona ni se usa fuera de la prueba).

Mensajes (D-127): palabras `gen_word_t` de 64 bits (`seL4_Word`), 8 palabras
y 2 segmentos; `GEN_MAX_BYTES` = (120 - 10) x 8 / 2 = 440 bytes por segmento.
Un `bytes` sin `fragment` no puede superar ese valor. Desde S12 (R1; D-255,
2), `fragment` admite además `total` y `offset`, juntas: nombran dos
parámetros `size` que el manejador del servidor recibe después de las
entradas, con la longitud total de la llamada y el desplazamiento del trozo
dentro de ella. Van en dos palabras de la petición, después de la de la
ventana; las llenan en cada trozo el despacho del monitor y el cliente
nativo, sin campos en el mapa, y el demultiplexor rechaza con
`INVALID_ARGUMENT` un trozo que termine después del total. `io.write` las
declara como `total` y `chunk_off`. Cada operación
declara en `errors` lo que puede devolver: estados neutros en `core/` y APIRET
de `api/errors.toml` en `os2/`. En el despacho, lo no declarado, una
respuesta mal formada y `range_error` o `else` = `"INTERNAL"` van a
`gen_internal_error`; un demultiplexor compilado con `GEN_CHECK_STATUS` llama
a `gen_status_undeclared` si la operación devuelve algo que no declara.

Desde H7b (R1; decisiones de implementación 1 y 2):

- `wrapper` en una entrada `remote`: la exportación del ordinal apunta a esa
  función local de la DLL del invitado en lugar del stub, que se sigue
  generando igual. Solo la admite `DOSCALLS.234` (`DosExit`), la tabla
  cerrada `ENVOLTORIOS` de `modelo.py`; en otra API, o en una entrada sin stub
  remoto (`local`, `private`, `provisional`), es un error de esquema. No es un
  mecanismo general de interceptores.
- Una entrada `private` puede nombrar como `op` una acción del monitor de la
  tabla cerrada `OPS_MONITOR` (hoy solo `monitor.context`). Sus `params` son
  exactamente los `u32` de la acción, sin `to`; el despacho los lee con
  `gen_guest_read` y devuelve lo que devuelve el gancho
  (`gen_monitor_context(pctx)` de `gen_dispatch.h`), sin mensaje ni IPC.

Desde H7b (R2): el gancho `gen_raise_exception(dll, ordinal, addr, escribe,
selofs)` recibe si el despacho escribía en la memoria del invitado y, para un
`ptr16`, el valor 16:16 del marco (`f_<p>`, 0 en un puntero plano), para que
el monitor dé la fila de D-302 de la causa.

