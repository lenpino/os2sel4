# IMPNOMBRE (grupo A)

Observa si la resolución de una importación por nombre distingue mayúsculas
(S6a). `IMPNOMBRE.EXE` lanza con `DosExecPgm` tres hijos que importan
`ImpnFuncion` de `IMPN.DLL` por nombre: `IMPNEXA` (como se exporta),
`IMPNMAY` (mayúsculas) e `IMPNMIN` (minúsculas). Por cada uno: APIRET, nombre
en el búfer de error y `RESULTCODES` (42 si el hijo corrió).

- **Dual:** no (D-160).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosExecPgm` (283). Los hijos importan `IMPN` por nombre y
  `DosExit`.
- **Excluido de la comparación:** no aplica.
