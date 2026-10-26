# TIEMPO (grupo F)

Observa el contador de milisegundos alrededor de `DosSleep` (Spec ST, R0 y
enmienda E1; D-191, D-215). Registra `QSV_MS_COUNT` (índice 14 de
`DosQuerySysInfo`) antes y después de `DosSleep(0)`, de `DosSleep(n)` con n
de 1 a 40 y de `DosSleep(100)` (casos `sleep0`, `sleep1` a `sleep40` y
`sleep100`: `pedido`, APIRET, `antes`, `despues` y `dif`), el paso de
`QSV_MS_COUNT` entre 321 lecturas separadas por `DosSleep(1)` (`paso`: los 20
primeros pasos, `p01` a `p20`; la `suma` de los 320; su media en centésimas
de ms, truncada, `media_c`; y su `mediana`) y `QSV_TIMER_INTERVAL` (índice
22, `intervalo`). La versión de E1 da el período medio del tic (la suma de
320 pasos) y la regla del primer tic en o después de `ahora + n`.

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosSleep` (229).
- **Excluido de la comparación:** los valores absolutos de `QSV_MS_COUNT`
  (`antes`, `despues`), cada paso (`p01` a `p20`), su suma y su media.
- **Desviación de os2sel4** (Spec ST, R5): `minimo sleep*.dif # D-190`
  (la diferencia debe ser al menos el `pedido` del caso, sin tope). Desde la
  enmienda E1 (D-215) la mediana del paso se compara con la referencia (31,
  como en ArcaOS: `QSV_MS_COUNT` avanza de a un tic de 31 ms) y
  `scripts/s6b_comprobar.py` exige en os2sel4 cada `dif` múltiplo de T y en
  (n, n + 2T], dos tics con n = 31 y la mediana T ± 1, también en la
  referencia. `QSV_TIMER_INTERVAL` se compara: 310, como en ArcaOS.
- **Corrida larga (26 de octubre de 2026, E1-R0):** fijó T = 31,0 ms
  (D-215); salida en `docs/investigacion/s0/2026-10-26/TIEMPO.TXT`,
  referencia en `test/fixtures/s0/TIEMPO.txt` y fila en `docs/fuentes.md`.
- **Primera versión (25 de octubre de 2026):** el caso `paso` leía
  `QSV_MS_COUNT` en una espera activa de 200 ms con un tope de 20 000 000
  lecturas. En ArcaOS se agotó antes de que el contador avanzara 200 ms
  (`agotado=1`): 20 000 000 lecturas y 8 cambios, con un menor paso de 1 ms.
  Esa versión no registraba la duración de la espera ni cada paso, así que no
  se atribuye causa. Se reemplazó por las lecturas separadas por
  `DosSleep(1)` (decisión del usuario); la salida está en
  `docs/investigacion/s0/2026-10-25/TIEMPO.TXT` y en `docs/fuentes.md`.
- **`TIEMPOS.EXE`** (Spec ST, R5): el mismo `tiempo.c` con `-DTIEMPO_S6B`,
  solo con `DosSleep(0)`, `DosSleep(50)` y `QSV_TIMER_INTERVAL`, para la
  lista `startup` de la imagen `s6b` (sin argumentos, D-169), como `SYSINFQ`.
  `S0.CMD` no la ejecuta; `scripts/s6b_comprobar.py` exige APIRET 0, el
  `QSV_TIMER_INTERVAL` de la referencia de `TIEMPO` y, con 50 ms, una
  diferencia múltiplo de T en (50, 50 + 2T] (E1).
