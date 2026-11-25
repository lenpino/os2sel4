Imagen de la sonda dual `ABREEXE` (Spec H7, R1; D-280 a D-283, D-288 y
D-289). Solo existe en B, porque el monitor necesita VT-x.

- **Contenido:** los servidores de producción con `files` (volúmenes `ram`
  y `bootfs`, y las retenciones de D-289) y `startup = ["ABREEXE.EXE"]`.
  `ABREEXE.EXE` es el binario de `scripts/s0-build.sh`, el mismo que corrió
  en ArcaOS en H7 R0 (`docs/investigacion/s0/2026-11-24/binarios/`).
- **Prueba:** `scripts/test-h7.sh B` espera «os2: arranque terminado» en COM2
  y compara COM1 con la referencia de ArcaOS `test/fixtures/s0/ABREEXE.txt`
  con `scripts/s0-compare.py` y las reglas de `test/s0/abreexe/reglas.txt`.
  Después corre en el contenedor `test_volumenes` (`test/files`) sobre el
  CPIO de esta imagen: el invariante de D-280 (2), los mismos bytes para el
  cargador y para `DosOpen` en cada archivo del bootfs.
