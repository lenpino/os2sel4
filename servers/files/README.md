# Servidor de archivos `files` (S12)

Servidor neutral de archivos en RAM (Spec S12; D-140, D-254 a D-256). No
incluye cabeceras de la personalidad OS/2 (A1): responde con estados neutros,
y la traducción a APIRET está en `api/errors.toml` y en el mapa (D-128).

- **Bucle único y síncrono (D-255, 4):** un solo hilo atiende un mensaje a
  la vez y no difiere respuestas. Un trozo de una escritura o de una lectura
  se completa antes del mensaje siguiente.
- **Protocolos:** `io` (`read`, `write`, `seek`, `query` y `flush`),
  `objref` (`open`, `drop` y `drop_all`; `add` responde `NOT_FOUND`, porque
  todo objeto nace de una apertura), `xfer` y `proclife`. No llama a ningún
  servidor.
- **Apertura (D-256):** `objects` llama a `objref.open` con un handle ya
  reservado. `files` interpreta el nombre canónico, las acciones, los modos
  y `cbFile`, y devuelve el objeto, los derechos y la acción.
- **Ventana (D-222):** con `window = true`. El demultiplexor generado toma
  la ventana del badge; la ranura del llamador (el TID del badge) es la
  clave de la reserva de D-255 (3).
- **Límite:** `files_space` de `[limits]` en `idl/servers.toml` (D-245, 8),
  `GEN_FILES_SPACE` en el código generado.
- **Núcleo:** `lib/files/`, puro y probado en el host (`test/files/`).
- **Volcado de prueba (Spec H6b, R7):** compilado con `OS2_FILES_VOLCADO`,
  solo en la imagen `h6bk` (`test/h6bk/README.md`), al cerrarse un handle
  abierto para escritura sobre un archivo cuyo nombre empieza con `\VIOKBD`,
  escribe el archivo entero en COM2 entre `files: volcado inicio
  nombre=<n> bytes=<tam>` y `files: volcado fin nombre=<n> bytes=<emitidos>`.
  Cubre el cierre por `objref.drop`, por `objref.drop_all` y por
  `proclife.exit`. Es instrumentación pura: no cambia respuestas, estados ni
  orden de procesamiento.
