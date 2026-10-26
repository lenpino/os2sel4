# TIEMPO (grupo F)

Observa el contador de milisegundos alrededor de `DosSleep` (Spec ST, R0;
D-191). Registra `QSV_MS_COUNT` (índice 14 de `DosQuerySysInfo`) antes y
después de `DosSleep(0)`, `DosSleep(1)`, `DosSleep(10)` y `DosSleep(100)`
(casos `sleep0` a `sleep100`: `pedido`, APIRET, `antes`, `despues` y `dif`), el menor
paso no nulo de `QSV_MS_COUNT` en una espera activa de 200 ms (`paso`:
`menor`, `cambios` y `agotado`, que vale 1 si el contador no avanzó en
20 000 000 lecturas) y `QSV_TIMER_INTERVAL` (índice 22, `intervalo`).

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosSleep` (229).
- **Excluido de la comparación:** los valores absolutos de `QSV_MS_COUNT`
  (`antes`, `despues`) y el número de cambios de la espera activa.
- **Desviaciones de os2sel4** (Spec ST, R5): `minimo sleep*.dif # D-190`
  (la diferencia debe ser al menos el `pedido` del caso, sin tope) y
  `desvio paso.menor 1 # D-191` (resolución de 1 ms). `QSV_TIMER_INTERVAL` se
  compara: 310, como en ArcaOS.
- **`TIEMPOS.EXE`** (Spec ST, R5): el mismo `tiempo.c` con `-DTIEMPO_S6B`,
  solo con `DosSleep(0)`, `DosSleep(50)` y `QSV_TIMER_INTERVAL`, para la
  lista `startup` de la imagen `s6b` (sin argumentos, D-169), como `SYSINFQ`.
  `S0.CMD` no la ejecuta; `scripts/s6b_comprobar.py` exige APIRET 0, la
  diferencia de al menos lo pedido y el `QSV_TIMER_INTERVAL` de la
  referencia de `TIEMPO`.
