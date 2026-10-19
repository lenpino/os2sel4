# CODEPAGE (grupo B)

Observa `DosQueryCp` con búferes de 0, 2, 4, 8, 12 y 64 bytes (`cp_N`) y
`DosQueryDBCSEnv` con páginas 0, 437, 850, 932, 1208 y 9999 y búferes de 2 y
16 bytes (`dbcs_P_N`), y con países 0, 1 y 999 (`pais_C`) (D-46, D-153,
D-166, D-167). Los búferes se llenan con `0xEE` antes de cada llamada.

- **Dual:** sí.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosQueryCp` (291) y `DosQueryDBCSEnv` (NLS 6).
- **Excluido de la comparación:** nada.
- **Variante `DBCS64`** (`S0.CMD` grupo C, `CODEPAGE-DBCS64`; R5):
  `DosQueryDBCSEnv` con búfer de 64 bytes, páginas 0, 437 y 850 y países 0 y 1
  (`dbcs64_P`, `pais64_C`), con 72 bytes escritos en la salida, para ver
  dónde termina el llenado con ceros.
