Mapa DLL.ordinal → servicio o constante, en TOML (S2; enmiendas S8 y S6b; D-30, D-42, D-43).

- `doscalls.toml`, `nls.toml`: una entrada `[[export]]` por ordinal, con
  `kind` `remote` (despachada por el monitor), `local` (resuelta en la DLL
  del invitado), `const` (constante absoluta, D-42) o `private`.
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
  acción local del monitor, sin IPC, que devuelve 0. `DosSleep` (229) los usa:
  `msec × 10^6` hacia `time.wait_for` y `DosSleep(0)` → `monitor.yield`.
