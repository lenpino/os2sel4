Imagen de las excepciones de DOSCALLS (Spec H7b, R1; D-297 a D-305 y las
decisiones de implementación de R1). Solo existe en B, porque el monitor
necesita VT-x.

- **Contenido:** los servidores de `h7` (`servers.toml` es el de `test/h7/`
  con otro `startup`) y tres programas de `scripts/s0-build.sh`:
  - `XCLANZA.EXE`, el único programa de `startup`, corre los demás como hijos
    con `EXEC_SYNC` y escribe sus `RESULTCODES`
    (`S0 XCLANZA.<caso> exec= terminate= result=`);
  - `EXCEPCIONES.EXE`, el binario de R0, el mismo que corrió en ArcaOS
    (`docs/investigacion/s0/2026-12-01c/binarios/`, SHA-256 `662a18d6…`),
    con las variantes que R1 puede ejecutar: `CADENA`, `QUITAR_MEDIO`,
    `DESENROLLAR`, `UNWIND0`, `NOCONT`, `DESORDEN` y `DIRECTO_USR`, y el
    hijo `HIJO_NOCONT` de `PADRE` (`NOCONT_HIJO`). `XCLANZA` escribe
    alrededor de ese hijo las mismas líneas que `PADRE`, para compararlo con
    la referencia derivada `test/fixtures/s0/EXCEPCIONES-NOCONT_HIJO.txt`;
  - `XCPRUEBA.EXE`, las pruebas propias de R1 (sus casos están en el
    comentario de `xcprueba.c`).
- **Prueba:** `scripts/test-h7b.sh B` espera `S0 XCLANZA.fin` en COM1 y
  «os2: arranque terminado» en COM2. Compara las 23 corridas de
  `EXCEPCIONES` con sus referencias de ArcaOS (`scripts/s0-compare.py
  --ocurrencia`) y comprueba con `scripts/h7b_comprobar.py` los
  `RESULTCODES`, los casos de `XCPRUEBA` y las líneas de COM2 (los rechazos de
  `monitor.context` y los fines de `os2proc.xcpt_end`). Las expectativas se
  derivan de constantes con nombre de `bsexcpt.h`, `bsedos.h`, `bseerr.h` y la
  IDL.
- **R2:** `XCLANZA` corre además las variantes con fallas del hardware
  (`BUSCAR`, `CONTINUAR`, `PILA`, `ANIDADA`, las diez fallas por causa,
  `ILEGAL` y `PRIVILEGIADA`), las pruebas propias del marco y de la pila de
  16 bits de `XCPRUEBA`, y `VIOKBDP.EXE`, la forma dual de `PUNTERO`, que
  escribe `VIOKBDP.TXT`. `files` la vuelca en COM2 (`OS2_FILES_VOLCADO`) y la
  prueba la compara con `test/fixtures/s0/VIOKBD-PUNTERO.txt`.
- **R3:** `XCLANZA` corre además `DIRECTO`, `PADRE` completa, `INT3`,
  `DOSEXIT`, `DOSEXIT_HILO`, `RETORNO` y `DESENR_AUSENTE`, las pruebas propias
  de la reentrada en una salida normal y de la reutilización de un TID
  (`SALIDA_*` de `XCPRUEBA`), y `XCTERM.EXE` con `XCTERMD.DLL`, que comprueba
  `fs:[0]` en la rutina de terminación del hilo 1 reiniciado. `LISTA` no corre:
  os2sel4 no exporta `DosExitList`. `EXCEPCIONES.EXE` es desde R3 el binario de
  `docs/investigacion/s0/2026-12-03/binarios/` (SHA-256 `9318775d…`).
- **ES no escribible** (revisión previa a R4,
  `docs/investigacion/h7b/2026-12-03-es/`): `ES_RAISE`, `ES_UNWIND` y
  `ES_SALIDA` de `XCPRUEBA`, y `ESINIT.EXE` con `ESINI.DLL`, cuya
  inicialización vuelve con ese ES.
- **R4:** `SENALESP.EXE` (`PNULO0` y `PNULO1`) y `SENALES.EXE`, los binarios
  que corrieron en ArcaOS (`docs/investigacion/s0/2026-12-01b/binarios/`),
  comparados con sus referencias. `PNULO0` termina con el contador en 1 y los
  procesos siguientes empiezan en 0.
- **Conservación:** cada corrida queda en `out/corridas/h7b/<fecha y hora>/`,
  como en `h7`.
