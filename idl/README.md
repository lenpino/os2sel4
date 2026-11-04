Servicios internos en TOML; los consume stubgen (S2; enmienda S8; D-30 a D-32, D-130).

- `core/`: servicios del núcleo, sin semántica de ninguna personalidad (D-97).
  Responden estados neutros (`core/status.toml`, D-128) y cada operación los
  declara en `errors`: `task`, `vm`, `vmctl`, `objects`, `console` y los
  protocolos `io` y `objref` (D-125).
- `os2/`: fachada OS/2 en el servidor con `personality` (`server =
  "personality"`): `os2proc`, `os2sys`, `os2mem` y, desde SM (R2), `os2sem`. Responden APIRET y declaran
  en `errors` los que pueden devolver (decisión 19 de S8). `os2proc.start_fail`
  y `start_done` son el protocolo privado del trampolín de DOSCALLS (S6b).
- `servers.toml`: servidores, límites, `implements` y orden de arranque (D-57).
  Desde S6b, el servidor con `personality` admite `startup` (hasta 16 nombres
  del *bootfs* que lanza en serie, D-147) y `startup_env` (cadenas del
  entorno, D-152), ambas de ASCII imprimible; `stubgen` las lleva a la tabla
  de arranque (`gen_startup`, `gen_startup_env`).
- El id de servicio 1 (antes `handle`) está retirado (D-126).
