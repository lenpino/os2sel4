# PUNTEROS (grupo C)

Observa qué devuelve el sistema ante punteros inválidos (D-51): un APIRET o
una excepción. Un proceso por caso (D-160), por argumento, bajo el manejador
de `lib/xcpt.c` (decisión de implementación 9): `WNULO0`, `WNULO5`, `W1000`,
`WALTO`, `WPCBNULO` (`DosWrite` con búfer nulo, en `0x1000`, en `0xFFFFF000`
o con `pcbActual` nulo) y `SNULO`, `S1000`, `SALTO` (`DosQuerySysInfo` con
búfer nulo, bajo y alto), `S20000000`, `S7FFFF000` y `SBFFFF000` (otras
direcciones altas, para ver si `info1` depende del puntero) y `D1000` (la
sonda escribe directamente en `0x1000`: el manejador informa la instrucción
misma, para comparar con la dirección que informa una falla dentro de una
API). Cada caso escribe además `ctx entorno=` con la dirección del bloque de
entorno (`[ESP+12]`). `DosWrite` escribe en un archivo temporal de un
disco local (`%TMP%` o `C:\`, como SEEK), para que el puntero se valide como
en un archivo real; solo se registran el APIRET y `pcbActual`, y el archivo
se borra sin leerlo, de modo que ningún byte del sistema llega a la salida
(decisión 12). Si una excepción termina el proceso, el archivo queda hasta
la próxima corrida de un caso de escritura, que lo reemplaza.

- **Dual:** no.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosOpen` (273), `DosClose` (257), `DosDelete` (259),
  `DosSetExceptionHandler` (354) y `DosUnsetExceptionHandler` (355).
- **Excluido de la comparación:** no aplica.
- **Salida:** `archivo.apiret` (casos `W*`), `manejador.apiret` y, por caso,
  `apiret` y `pcbactual`, o `xcpt`, `dir`, `info0` e `info1` con
  `errorlevel=99`; al final, `cerrar.apiret` y `borrar.apiret`.
