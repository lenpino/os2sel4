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
- **Variante `Q31`** (`S0.CMD` grupo B, `SYSINFO-Q31`; Spec S0, R7b; D-178):
  los índices del nivel 4.5 (`QSV_MAX` = 31 en el `bsedos.h` del Toolkit
  4.5): `todo` con 1 a 31 juntos (y `w31`, la palabra siguiente), `q01` a
  `q31` por separado y `rango_1_32`. Los índices 27 y 28 (memoria alta libre)
  también varían por naturaleza; antes de comparar esta variante habrá que
  decidir su exclusión.
