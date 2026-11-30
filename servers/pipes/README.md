# Servidor de pipes `pipes` (H7)

Servidor neutral de pipes anónimos (Spec H7, R4; D-285, D-295, D-296). No
incluye cabeceras de la personalidad OS/2 (A1): responde con estados
neutros, y la traducción a APIRET está en `api/errors.toml` y en el mapa
(D-128). Un pipe es un objeto con dos extremos: el de lectura y el de
escritura.

- **Propiedad (D-285):** `objects` administra los handles; `pipes`
  administra los extremos, los búferes y las operaciones. `os2` no
  participa en la E/S del pipe.
- **Creación (D-295, 1):** `objects.create_pair` reserva dos índices y llama
  a `objref.create_pair`, que crea el pipe y registra las dos referencias.
  Si algo falla, no queda nada: ni el pipe, ni sus bloques, ni una de las
  dos referencias.
- **Referencias (D-122):** `objref.add` agrega una copia, por
  `DosDupHandle` o por herencia. El extremo sale de los derechos: con
  `READ`, el de lectura; con `WRITE`, el de escritura. Cada extremo cuenta
  sus referencias y sus operaciones en curso.
- **Fin del otro extremo (D-295, 4; D-296, 1):** cuando se suelta la
  última referencia de escritura, las lecturas reciben lo que queda y
  después 0 bytes (fin de datos). Cuando se suelta la última de lectura, se
  vacía el búfer y las escrituras reciben `PEER_CLOSED`, que el mapa traduce
  a 109 con `pcbActual` = 0.
- **Respuestas diferidas (D-296, 2):** `defers = ["io.read", "io.write"]`
  en `servers.toml`. Una lectura sobre un pipe vacío y una escritura que no
  cabe esperan en dos colas FIFO por pipe. Solo el trozo de desplazamiento 0
  de una lectura espera; los trozos de continuación devuelven lo que haya.
- **D-223 completa (sin la excepción de D-292):** `xfer.drain` descarta sin
  responder las operaciones de la ranura antes de responder.
  `proclife.exit` (`exit_order` 1, antes de `objects` y de memoria, D-295, 3)
  descarta las del proceso y suelta sus referencias.
- **Semántica provisional (D-295, 5):** una escritura copia lo que cabe y
  espera el resto. La capacidad la fija el mapa (`monitor.pipe_size`: los
  16 bits bajos de `cb`, o 512 si dan 0).
- **Límites:** `pipes_space` (bytes de búfer, en bloques de 512) y
  `pipes_max` (pipes) de `[limits]` en `idl/servers.toml`; 4096 referencias
  en `pipes.c`. Sin lugar: `NO_MEMORY` o `QUOTA_EXCEEDED`.
- **Núcleo:** `lib/pipes/`, puro y probado en el host (`test/pipes/`), en
  la mutación de `scripts/mutar.py`.
