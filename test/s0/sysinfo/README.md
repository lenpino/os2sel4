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
  varían por naturaleza y se excluyen como los demás valores variables; 29 a
  31 se comparan.
- **`SYSINFQ.EXE`** (Spec S9, R7): el mismo `sysinfo.c` compilado con
  `-DSYSINFO_Q31`, que hace siempre la variante Q31 sin argumento, para la
  lista `startup` de la imagen `s9p` (que no pasa argumentos, D-169). `S0.CMD`
  no la ejecuta. Al comparar su salida con `SYSINFO-Q31`, las reglas
  `desvio` de `[Q31]` exigen los valores documentados de os2sel4.
