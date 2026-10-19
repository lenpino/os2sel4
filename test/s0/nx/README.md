# NX (grupo D)

Observa si se puede ejecutar código en memoria sin `PAG_EXECUTE` (D-81). Un
proceso por caso (D-160), bajo el manejador de `lib/xcpt.c`: `DATOS` (memoria
`PAG_READ | PAG_WRITE`), `PILA` (un arreglo en la pila) y `EXEC` (con
`PAG_EXECUTE`, caso de control). Cada caso escribe un `ret` (C3h) y lo
llama: `ejecuto=1` si vuelve, o la excepción. La CPU de la VM (bit NX) está
en la cabecera; si VirtualBox oculta NX, el resultado no es concluyente
(Spec S0, «Riesgos»).

- **Dual:** no.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosAllocMem` (299), `DosFreeMem` (304), `DosSetExceptionHandler`
  (354) y `DosUnsetExceptionHandler` (355).
- **Excluido de la comparación:** no aplica.
