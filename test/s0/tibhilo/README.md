# TIBHILO (grupo A)

Observa la distancia entre los bloques por hilo de dos hilos (D-40, D-165) y
la memoria local de hilo (D-45): dirección, contenido visto por cada hilo y
bloques siguientes.

- **Dual:** no (D-160).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosCreateThread` (311), `DosWaitThread` (349) y
  `DosAllocThreadLocalMemory` (454).
- **Excluido de la comparación:** no aplica.
- **Casos:** `tlm1` a `tlm3`, `crear`, `esperar`, `hilo1`, `hilo2` y
  `derivado` (`ptib2_dif`, `pila_dif`).
- **Variante `VIVO`** (`S0.CMD` grupo C, `TIBHILO-VIVO`; R5): el hilo 2 queda
  vivo hasta que el hilo 1 lo libera; `vivo_nowait` es `DosWaitThread` con
  `DCWW_NOWAIT` sobre el hilo vivo y `vivo_wait`, con `DCWW_WAIT` tras
  liberarlo. Escribe también la cola del bloque (`cola28`, `cola2c`) de los
  dos hilos.
