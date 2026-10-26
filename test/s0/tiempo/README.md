# TIEMPO (grupo F)

Observa el contador de milisegundos alrededor de `DosSleep` (Spec ST, R0;
D-191). Registra `QSV_MS_COUNT` (índice 14 de `DosQuerySysInfo`) antes y
después de `DosSleep(0)`, `DosSleep(1)`, `DosSleep(10)` y `DosSleep(100)`
(casos `sleep0` a `sleep100`: `pedido`, APIRET, `antes`, `despues` y `dif`), el
paso de `QSV_MS_COUNT` entre 21 lecturas separadas por `DosSleep(1)` (`paso`:
`p01` a `p20` y su `mediana`) y `QSV_TIMER_INTERVAL` (índice 22, `intervalo`).

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosSleep` (229).
- **Excluido de la comparación:** los valores absolutos de `QSV_MS_COUNT`
  (`antes`, `despues`) y cada paso (`p01` a `p20`).
- **Desviaciones de os2sel4** (Spec ST, R5): `minimo sleep*.dif # D-190`
  (la diferencia debe ser al menos el `pedido` del caso, sin tope) y
  `desvio paso.mediana 1|2 # D-191` (resolución de 1 ms; en ArcaOS, el tic de
  la referencia). `QSV_TIMER_INTERVAL` se compara: 310, como en ArcaOS.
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
  `S0.CMD` no la ejecuta; `scripts/s6b_comprobar.py` exige APIRET 0, la
  diferencia de al menos lo pedido y el `QSV_TIMER_INTERVAL` de la
  referencia de `TIEMPO`.
