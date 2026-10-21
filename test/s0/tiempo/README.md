# TIEMPO (grupo F)

Observa el contador de milisegundos alrededor de `DosSleep` (Spec ST, R0;
D-191). Registra `QSV_MS_COUNT` (índice 14 de `DosQuerySysInfo`) antes y
después de `DosSleep(0)`, `DosSleep(1)`, `DosSleep(10)` y `DosSleep(100)`
(casos `sleep0` a `sleep100`: APIRET, `antes`, `despues` y `dif`), el menor
paso no nulo de `QSV_MS_COUNT` en una espera activa de 200 ms (`paso`:
`menor`, `cambios` y `agotado`, que vale 1 si el contador no avanzó en
20 000 000 lecturas) y `QSV_TIMER_INTERVAL` (índice 22, `intervalo`).

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosSleep` (229).
- **Excluido de la comparación:** los valores absolutos de `QSV_MS_COUNT`
  (`antes`, `despues`) y el número de cambios de la espera activa. Las
  diferencias (`dif`) y el paso dependen de la resolución del reloj: en
  os2sel4 se aceptan diferencias mayores o iguales al pedido y el paso de
  1 ms (D-191). Esas reglas se agregan en ST R5, con la salida de ArcaOS a
  la vista.
