# GDT (grupo D)

Observa la GDT desde el anillo 3 (D-104): `SGDT` (base y límite) en `GDT`, y
en `GDT-LECTURA` (proceso propio, bajo el manejador de `lib/xcpt.c`) la
lectura de un byte en la base con el DS plano. Solo se escribe si la
lectura terminó (`leyo=1`) o la excepción; nunca el valor (D-04, D-162;
decisión de implementación 13).

- **Dual:** no.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosSetExceptionHandler` (354) y `DosUnsetExceptionHandler` (355).
- **Excluido de la comparación:** no aplica.
