# DLLSCAN (grupo E)

Resume los metadatos LX de las DLL de ArcaOS (D-148, D-162): indicadores de
inicialización y terminación (globales o por proceso), DLL sin rutina de
entrada, objetos compartidos, tipos de entrada (incluidas las de tipo 01h en
objetos de 32 bits), tipado 80h y *forwarders*. No es una sonda: `S0.CMD E`
copia `\OS2\DLL\*.DLL` y `\OS2\*.DLL` de la unidad de arranque a
`Y:\S0\DLLSCAN\` y `scripts/s0-collect.sh` ejecuta
`scripts/s0-dllscan.py` sobre esa carpeta, que deja el resumen en
`DLLSCAN-RESUMEN.txt`.

- Solo se leen el encabezado, la tabla de objetos y la tabla de entradas;
  nunca las páginas. Las DLL no se versionan ni se copian al repositorio, y
  el resumen tiene solo conteos, sin nombres de módulos.
- Prueba en el host: `test/host/test_s0_dllscan.py`.
