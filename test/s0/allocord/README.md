# ALLOCORD (grupo D)

Observa el orden de las direcciones de `DosAllocMem` y la reutilización de
huecos (`ejecucion-os2.md` §3.1): 4 KB, 64 KB, 128 KB y 4 KB; se libera el
segundo y se pide 64 KB; se libera el tercero y se piden 4 KB y 128 KB
(`PAG_COMMIT | PAG_READ | PAG_WRITE`).

- **Dual:** sí (corre en os2sel4).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosAllocMem` (299) y `DosFreeMem` (304).
- **Excluido de la comparación:** `*.dir` (direcciones absolutas); se
  comparan `menos_a1` (diferencia con el primer bloque), los APIRET y los
  indicadores `derivado.reusa_*` (decisión de implementación 14).
