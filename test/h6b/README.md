Imagen de la sonda dual `LDTD` (Spec H6b, R3; D-275, D-277, D-278). Solo existe en B,
porque el monitor necesita VT-x.

- **Contenido:** el servidor OS/2 de producción con `startup = ["LDTD.EXE"]`.
  `LDTD.EXE` es la variante dual de la sonda `LDT`: las mismas fuentes de
  `test/s0/ldt/` con `LDT_DUAL`, sin manejador de excepciones y sin
  DOSCALLS 425 ni 426. Sus casos están en el comentario de
  `test/s0/ldt/ldt.c`; sus reglas de comparación, en
  `test/s0/ldtd/reglas.txt`.
- **Monitor:** con `OS2_LDT_MEDIDA`, que escribe en COM2 «monitor: ldt
  cerrojo publicar|retirar bytes=<n> ns=<t>» después de un objeto de 16 MB o
  más. Es la medición del tiempo máximo de retención del cerrojo que pide R3;
  el caso `grande` de la sonda crea y libera un objeto de 32 MB.
- **Prueba:** `scripts/test-h6b.sh B` espera el fin de la sonda en COM1 y
  «os2: arranque terminado» en COM2. Si existe la referencia de ArcaOS
  `test/fixtures/s0/LDTD.txt`, la compara con `scripts/s0-compare.py`; si no,
  muestra la salida y termina con código 3.
- **Referencia de ArcaOS:** `S0 LDTD` en ArcaOS deja `OUT\LDTD.TXT` y, en un
  segundo proceso, `OUT\LDTD-SEGUNDA.TXT`. La segunda salida sirve para
  comprobar que `SLDT` no varía entre ejecuciones (D-278, 2); la referencia
  de la comparación es la primera.
