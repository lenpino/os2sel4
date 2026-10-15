Volcados de módulos LX.

- `lxdump.c` (S6a, R6; D-74): volcado normalizado hecho solo con `lib/lx`
  (objetos, EIP y ESP, módulos importados, páginas expandidas, importaciones
  usadas por los fixups, procedimientos importados con el bit 7 de `LEN`
  aparte y entradas). Lo compila `test/lx/Makefile`; la salida de `hello.exe`
  está versionada en `test/fixtures/hello.lxdump.txt` (`make -C test/lx
  fixture` la regenera).
- `lxdump.py` (S1; D-39, D-44): importaciones y compresión de páginas según
  `wdump`, para `scripts/dump-imports.sh`.
