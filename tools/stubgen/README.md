Generador de stubs en Python, solo en build; su salida va a out/gen/ (S2; D-31, D-32).

- `stubgen.py --idl idl --api api [--out out/gen]`: valida las entradas y, con
  `--out`, genera el código. Ante un error escribe `archivo:clave: motivo` y
  termina con código 1.
- `modelo.py`: carga y validación de la IDL, el mapa y `api/errors.toml` (R1).
- `tests/`: pruebas en Python (`python3 -m unittest discover -s tools/stubgen/tests`).
