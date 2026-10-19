# INITRET (grupo A)

Observa el valor de retorno de la rutina de inicialización de una DLL
(D-150: 0 = fallo, 295) y la terminación de las DLL ya inicializadas cuando
otra falla (S13). Una variante por proceso, por argumento:

- `INITRET-CARGA`: `DosLoadModule` de `IRET0`, `IRET1`, `IRET2` e `IRETM`
  (rutinas que devuelven 0, 1, 2 y `0xFFFFFFFF`).
- `INITRET-EXEC`: `DosExecPgm` de `IREXE0.EXE`, que importa `IRET0`.
- `INITRET-CADENA`: `DosLoadModule` de `IRCAD` (devuelve 0), que importa
  `IRTERM` (inicialización correcta, terminación que escribe en el handle 2).

- **Dual:** no (D-160).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosLoadModule` (318) y `DosExecPgm` (283). `IREXE0.EXE` importa
  `IRET0` 1 y `DosExit`; `IRCAD` importa `IRTERM` 1; `IRTERM`, `DosWrite`.
- **Excluido de la comparación:** no aplica.
