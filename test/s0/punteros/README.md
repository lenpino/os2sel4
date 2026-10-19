# PUNTEROS (grupo C)

Observa qué devuelve el sistema ante punteros inválidos (D-51): un APIRET o
una excepción. Un proceso por caso (D-160), por argumento, bajo el manejador
de `lib/xcpt.c` (decisión de implementación 9): `WNULO0`, `WNULO5`, `W1000`,
`WALTO`, `WPCBNULO` (`DosWrite` con búfer nulo, en `0x1000`, en `0xFFFFF000`
o con `pcbActual` nulo) y `SNULO`, `S1000`, `SALTO` (`DosQuerySysInfo` con
búfer nulo, bajo y alto). `DosWrite` va al dispositivo `NUL`, para que
ningún byte de una dirección del sistema llegue a la salida (decisión 12).

- **Dual:** no.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosOpen` (273), `DosClose` (257), `DosSetExceptionHandler` (354) y
  `DosUnsetExceptionHandler` (355).
- **Excluido de la comparación:** no aplica.
- **Salida:** `nul.apiret`, `manejador.apiret` y, por caso, `apiret` y
  `escritos`, o `xcpt`, `dir`, `info0` e `info1` con `errorlevel=99`.
