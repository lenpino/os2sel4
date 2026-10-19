# SYSINFO (grupo B)

Observa `DosQuerySysInfo` (D-153, D-170): los índices 1 a 26 juntos
(`todo`) y por separado (`qNN`, incluido el 13), rangos inválidos
(`rango_A_B`) y búfer insuficiente (`corto_A_B_N`). Los búferes se llenan
con `0xEE` antes de cada llamada.

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348) y `DosExit`
  (234).
- **Excluido de la comparación:** los índices 14 a 21, 24 y 25 en `todo` y
  en `qNN` (tiempo, memoria, sesión y PID, variables por naturaleza).
