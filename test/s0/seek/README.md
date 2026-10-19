# SEEK (grupo C)

Observa `DosSetFilePtr` con métodos inválidos (3 y `0xFFFFFFFF`), un
desplazamiento negativo y posiciones resultantes sobre 2 GB y sobre 4 GB,
sobre un archivo temporal, y con los métodos 0 a 3 sobre la consola (`CON`)
(valores provisionales 1 y 87 de S8). El archivo va en `%TMP%` o en `C:\`,
nunca en `Y:`, y se borra al terminar (decisión de implementación 10).

- **Dual:** no.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosOpen` (273), `DosSetFilePtr` (256), `DosClose` (257) y
  `DosDelete` (259).
- **Excluido de la comparación:** no aplica.
- **Casos:** `archivo`, `metodo_3`, `metodo_ffffffff`, `negativo`,
  `a_7fffffff`, `mas_1`, `mas_7fffffff`, `mas_1b`, `fin_menos_1`, `cerrar`,
  `borrar`, `consola` y `con_metodo_0` a `con_metodo_3` (APIRET y posición).
