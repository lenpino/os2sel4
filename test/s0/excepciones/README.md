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
- **Variantes de H7b, R0** (D-300 a D-302): `BUSCAR`, `DOSEXIT`, `DIRECTO`,
  `DIRECTO_USR`, `PILA`, `ANIDADA`, `QUITAR_MEDIO`, `DESORDEN`, `ILEGAL` y
  `PRIVILEGIADA`; `PADRE` corre además los hijos trazados `HIJO_BUSCAR`,
  `HIJO_DOSEXIT`, `HIJO_NOCONT` y `HIJO_DESORDEN`, que escriben cada llamada al manejador en
  la salida del padre. Cada llamada se escribe en el momento (`traza`), y un
  contador corta un bucle con el código 97. `PILA` escribe valores que
  dependen de la implementación (distancias al ESP de la falla, registros de
  segmento, palabras de `pDispatcherContext`): `reglas.txt` los excluye.
