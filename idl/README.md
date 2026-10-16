Servicios internos en TOML; los consume stubgen (S2; enmienda S8; D-30 a D-32, D-130).

- `core/`: servicios del núcleo, sin semántica de ninguna personalidad (D-97).
  Responden estados neutros (`core/status.toml`, D-128) y cada operación los
  declara en `errors`: `task`, `vm`, `vmctl`, `objects`, `console` y los
  protocolos `io` y `objref` (D-125).
- `os2/`: fachada OS/2 en el servidor con `personality` (`server =
  "personality"`): `os2proc`, `os2sys` y `os2mem`. Responden APIRET y declaran
  en `errors` los que pueden devolver (decisión 19 de S8).
- `servers.toml`: servidores, límites, `implements` y orden de arranque (D-57).
- El id de servicio 1 (antes `handle`) está retirado (D-126).
