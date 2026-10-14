Generador de stubs en Python, solo en build; su salida va a out/gen/ (S2; D-31, D-32).

- `stubgen.py --idl idl [--idl dir ...] --api api [--servers idl/servers.toml]
  [--out out/gen]`: valida las entradas y, con `--out`, genera el código. Varias
  `--idl` se combinan (enmienda S3, E6). Ante un error escribe
  `archivo:clave: motivo` y termina con código 1.
- `gen_c.py`: interfaces, despacho, demultiplexores, stubs cliente y constantes
  (R4–R6); disposición del CSpace (`include/gen_cspace.h`) y tabla de arranque
  de la root task (`roottask/gen_boot_table.c/.h`) (enmienda S3, E3 a E5).
- `gen_guest.py`: stubs del invitado y exportaciones de wlink (R3).
- `modelo.py`: carga y validación de `idl/servers.toml`, la IDL, el mapa y
  `api/errors.toml` (R1 y E2).
- `tests/`: pruebas en Python (`python3 -m unittest discover -s tools/stubgen/tests`).
- `scripts/stubgen.sh` genera `out/gen/` y enlaza el `DOSCALLS.DLL` de prueba en
  `out/test-dll/` (no se versiona ni se usa fuera de la prueba).
