# Sonda `VIOKBD` en ArcaOS, tercera corrida (14 de noviembre de 2026; Spec H6, R4)

Corrida de `VIOKBD.EXE` (`beacc2a`) solo en ventana: el grupo K con el
barrido de `ESC[…m` (decisión 1 de R4) y el caso manual KM con la línea de
95 caracteres y `KEYB US` (decisión 2 de R4). Las dos salidas terminaron con
`fin ok=1` y `errorlevel=0`, y la autoprueba dio `apiret=0` y `canarios=1`.
Las copias con sufijo `-1` y `-2` de la carpeta compartida eran idénticas a
las de `2026-11-14/` y `2026-11-14b/` y no se repiten.

- **Barrido de `ESC[…m`:** 66 casos `sgr_*`, todos con la `Z` escrita.
  Resultado y lectura en la fila «`ESC[…m` en ArcaOS» de `docs/fuentes.md`;
  la prueba `sgr_barrido` de `test/textses` reproduce los 66.
- **Línea de 95 caracteres:** 95 lecturas `car_*`. La línea se escribió
  desalineada (la primera lectura es `!`, no el espacio), con Bloq Mayús en
  las mayúsculas y cuatro lecturas de AltGr. Las marcas `distinto` comparan
  por posición y por eso casi todas aparecen. Se usaron los pares
  carácter-scan de cada lectura, no la posición: 86 caracteres distintos.
  Faltan `"`, `#`, `'`, `+`, `:`, `;`, `=` y `` ` ``; `|` solo llegó con la
  tecla ISO 0x56. Detalle en la fila «Scan codes de ASCII imprimible en
  ArcaOS» de `docs/fuentes.md`.
- Sin los casos `sgr_*`, `VIOKBD-VENTANA.TXT` es idéntica a la de la
  segunda corrida (`2026-11-14b/`), línea a línea.
