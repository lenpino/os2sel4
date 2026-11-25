# DLLSCAN (grupo E)

Resume los metadatos LX de las DLL de ArcaOS (D-148, D-162): indicadores de
inicialización y terminación (globales o por proceso), DLL sin rutina de
entrada, objetos compartidos, tipos de entrada (incluidas las de tipo 01h en
objetos de 32 bits), tipado 80h y *forwarders*. No es una sonda: `S0.CMD E`
copia `\OS2\DLL\*.DLL` y `\OS2\*.DLL` de la unidad de arranque a
`Y:\S0\DLLSCAN\` y `scripts/s0-collect.sh --dllscan` ejecuta
`scripts/s0-dllscan.py` sobre esa carpeta (solo con autorización previa del
usuario), que deja el resumen en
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
- **Ordinales de `DOSCALL1.DLL`** (Spec S0, R7b; D-178): en ArcaOS no hay un
  archivo `DOSCALLS.DLL`; el módulo que implementa lo que los programas
  importan como `DOSCALLS` es `DOSCALL1.DLL`, y sus ordinales de 32 bits no
  tienen nombre. `s0-dllscan.py --ordinales <DLL>` lista los ordinales por
  tipo de entrada (rangos) y los nombres que existan; `s0-collect.sh --dllscan` lo
  deja en `DOSCALL1-ORDINALES.txt`. Sirve para confirmar que un ordinal tomado de
  las bibliotecas de importación del Toolkit 4.5 (`OS2386.LIB`), o de kLIBC y
  osFree, existe y es una entrada de 32 bits.
- `s0-dllscan.py --exportaciones <DLL> --solo exportaciones.txt` lista
  ordinal, nombre, tabla y tipo de las API de `exportaciones.txt` en una DLL
  que nombre sus exportaciones, con una línea `falta` por cada una sin
  exportación.
- Prueba en el host: `test/host/test_s0_dllscan.py`.
