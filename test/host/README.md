Pruebas sin seL4 que corren en el host (S2, S6a).

S2 (R7): pruebas en C del código que genera `stubgen`, con transporte y
memoria del invitado falsos (D-52).

- `test_dispatch.c`: despacho del monitor (validación, fragmentación, fallas).
- `test_demux.c`: stubs cliente y demultiplexores, en lazo por el transporte falso.
- `falso_transporte.c`, `falso_guest.c`: implementaciones falsas de las interfaces.
- `test_constantes.c`: tabla de constantes del mapa real (vacía); `test_ejemplo.c`
  con el mapa de `ejemplo/api/` (una entrada `const` y on_bad_pointer = "exception").
- `make -C test/host run` compila contra `out/gen/` y ejecuta las pruebas.
