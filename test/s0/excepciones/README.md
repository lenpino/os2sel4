# EXCEPCIONES (grupo L)

Evidencia para H7b (Spec H7, R0; D-105, D-279, 2; D-284): la cadena de
`fs:[0]`, los códigos de las fallas de acceso por causa, la continuación, el
desenrollado y la terminación sin manejador. Un proceso por variante
(D-160); las variantes están en el comentario de `excepciones.c` y las
rutinas en ensamblador, en `xcasm.asm`.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`,
  `DosAllocMem`, `DosFreeMem`, `DosExecPgm` (283, solo `PADRE`),
  `DosSetExceptionHandler` (354), `DosUnsetExceptionHandler` (355),
  `DosRaiseException` (356) y `DosUnwindException` (357).
- **Dual:** sí, cuando H7b implemente la entrega. No escribe direcciones ni
  selectores como valores, salvo `falla.info1`, que la comparación excluye.
- **No bloquea R0 de H7** (D-284).
