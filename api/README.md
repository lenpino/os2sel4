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
