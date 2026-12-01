Imagen de la sonda dual `ABREEXE` (Spec H7, R1; D-280 a D-283, D-288 y
D-289). Solo existe en B, porque el monitor necesita VT-x.

- **Contenido:** los servidores de producción con `files` (volúmenes `ram`
  y `bootfs`, y las retenciones de D-289) y `startup = ["ABREEXE.EXE",
  "HIJOS.EXE"]`. Desde R2, también `EXERNOM.EXE` e `IMPN.DLL` (el hijo del
  caso `harderror`), `HIJOSP.EXE` (el hijo del caso `entorno_path`, que
  solo se encuentra por el `PATH` del padre) y `startup_env = ["HIJOSVAR=0", "PATH=D:\\"]`: el
  `PATH` para la búsqueda del EXE de `DosExecPgm` (decisión 1 de R2) y la
  variable del caso `vigente`, que `S0.CMD` fija en ArcaOS. Desde R3,
  `HERENCIA.EXE` al final de `startup`: la herencia de handles, `DosDupHandle`,
  `DosSetFHState` y `DosQueryFHState` (D-287, D-294). Sus archivos de
  trabajo van a `C:\` (el volumen `ram`), porque el entorno no tiene `TMP`.
  Desde R4, el servidor `pipes` (D-285, D-295) y `PIPES.EXE` al final de
  `startup`: los pipes anónimos, con su hijo `PIPES.EXE H eco` del caso
  `redir`. Desde R5, `LANZA.EXE` al final de `startup`, con `WDUMP.EXE`,
  `EXE2BIN.EXE` y `WTOUCH.EXE` de N4 (sin cambios) y las `VIOCALLS.DLL` y
  `KBDCALLS.DLL` que declaran: cada uno corre como hijo con el handle 1 en
  un pipe y se encuentra por `PATH=D:\`.
  `ABREEXE.EXE` es el binario de `scripts/s0-build.sh`, el mismo que corrió
  en ArcaOS en H7 R0 (`docs/investigacion/s0/2026-11-24/binarios/`).
- **Prueba:** `scripts/test-h7.sh B` espera «os2: arranque terminado» en COM2
  y la última línea de `HERENCIA` y de `PIPES`, y compara COM1 con las
  referencias de ArcaOS `test/fixtures/s0/ABREEXE.txt`, `HIJOS.txt`, desde
  R3, `HERENCIA.txt` y, desde R4, `PIPES.txt` con `scripts/s0-compare.py` y las reglas de cada sonda. Las
  excepciones de programa (tipo 1 y 2) de los hijos de `HIJOS` son
  esperadas; una terminación interna o de protocolo (tipo 3 o mayor) es una
  falla.
  Después corre en el contenedor `test_volumenes` (`test/files`) sobre el
  CPIO de esta imagen: el invariante de D-280 (2), los mismos bytes para el
  cargador y para `DosOpen` en cada archivo del bootfs.
- **Conservación** (decisión del 29 de noviembre de 2026): cada corrida
  queda en `out/corridas/h7/<fecha y hora>/`, fuera de `out/B-h7`, que cada
  build de `h7` borra. La carpeta tiene `com1.log`, `serial.log`,
  `comparacion.txt` (la salida de `s0-compare.py` y el código de salida),
  `commit.txt` (el commit y los cambios sin commit) y `sha256.txt` (la
  imagen, el kernel, la root task y las sondas usadas).
