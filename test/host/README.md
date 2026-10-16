Pruebas sin seL4 que corren en el host (S2, S6a; enmienda S8).

S2 (R7) y S8 (R1): pruebas en C del código que genera `stubgen`, con
transporte, memoria del invitado y caché de rutas falsos (D-52, D-123).

- `ejemplo/`: IDL (`idl/core/`, `idl/os2/`, `servers.toml`) y mapa (`api/`) de
  ejemplo, que no dependen de `idl/` ni de `api/`. Cubren tipos de 64 bits,
  estados, protocolos con dos implementadores, `route`, `invalidates`, tablas
  de valores y bits, conversiones de ancho y `special`.
- `test_dispatch.c`: despacho del monitor con el mapa de ejemplo (validación,
  fragmentación, enrutamiento con reintento, traducción de estados, tablas,
  conversiones, valor especial e `INTERNAL`).
- `test_demux.c`: stubs cliente y demultiplexores de la IDL de ejemplo, en
  lazo por el transporte falso, con `GEN_CHECK_STATUS`.
- `test_ejemplo.c`: tabla de constantes y on_bad_pointer = "exception".
- `test_doscalls.c`: despacho del mapa real de DOSCALLS (las APIs de los
  casos 8 a 16 de S4).
- `test_constantes.c`, `test_cspace.c`: constantes, CSpace y tabla de arranque
  de `idl/` y `api/` reales; `test_cpio_elf.c`: parser CPIO y ELF de la root task.
- `falso_transporte.c`, `falso_guest.c`, `falso_objclient.c`: implementaciones
  falsas de las interfaces.
- `make -C test/host ejemplo` ejecuta solo las pruebas de la IDL de ejemplo;
  `make -C test/host run`, también las de `out/gen/`.
