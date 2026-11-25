Imagen de la sonda dual `ABREEXE` (Spec H7, R1; D-280 a D-283, D-288 y
D-289). Solo existe en B, porque el monitor necesita VT-x.

- **Contenido:** los servidores de producción con `files` (volúmenes `ram`
  y `bootfs`, y las retenciones de D-289) y `startup = ["ABREEXE.EXE",
  "HIJOS.EXE"]`. Desde R2, también `EXERNOM.EXE` e `IMPN.DLL` (el hijo del
  caso `harderror`) y `startup_env = ["HIJOSVAR=0", "PATH=D:\\"]`: el
  `PATH` para la búsqueda del EXE de `DosExecPgm` (decisión 1 de R2) y la
  variable del caso `vigente`, que `S0.CMD` fija en ArcaOS.
  `ABREEXE.EXE` es el binario de `scripts/s0-build.sh`, el mismo que corrió
  en ArcaOS en H7 R0 (`docs/investigacion/s0/2026-11-24/binarios/`).
- **Prueba:** `scripts/test-h7.sh B` espera «os2: arranque terminado» en COM2
  y compara COM1 con las referencias de ArcaOS `test/fixtures/s0/ABREEXE.txt`
  y `HIJOS.txt` con `scripts/s0-compare.py` y las reglas de cada sonda. Las
  excepciones de programa (tipo 1 y 2) de los hijos de `HIJOS` son
  esperadas; una terminación interna o de protocolo (tipo 3 o mayor) es una
  falla.
  Después corre en el contenedor `test_volumenes` (`test/files`) sobre el
  CPIO de esta imagen: el invariante de D-280 (2), los mismos bytes para el
  cargador y para `DosOpen` en cada archivo del bootfs.
