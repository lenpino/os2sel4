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
- Claves del resumen: `entradas_tipo_XXh` cuenta entradas, y
  `modulos_con_entradas_tipo_XXh` los módulos con al menos un *bundle* de
  entradas de ese tipo (tabla de entradas, LX §2.8; nunca tipos de página).
  `ordinales_saltados_00h` y `modulos_con_ordinales_saltados_00h` cuentan los
  ordinales que saltan los *bundles* de tipo 00h y los módulos que los
  tienen.
- **Exportaciones de `DOSCALLS.DLL`** (Spec S0, R7b; D-178):
  `s0-dllscan.py --exportaciones <DLL> --solo exportaciones.txt` lista
  ordinal, nombre, tabla de nombres (residente o no residente) y tipo de
  entrada de las API de `exportaciones.txt` (las 10 de `hello.exe` y la
  familia «L» del Toolkit 4.5), con una línea `falta` por cada una sin
  exportación. `s0-collect.sh` lo deja en `DOSCALLS-EXPORTACIONES.txt` si
  `Y:\S0\DLLSCAN\DOSCALLS.DLL` existe; se versiona solo ese listado. Los
  ordinales se corroboran con kLIBC u osFree.
- Prueba en el host: `test/host/test_s0_dllscan.py`.
