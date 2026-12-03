# EXCEPCIONES (grupo L)

Evidencia para H7b (Spec H7, R0; D-105, D-279, 2; D-284): la cadena de
`fs:[0]`, los códigos de las fallas de acceso por causa, la continuación, el
desenrollado y la terminación sin manejador. Un proceso por variante
(D-160); las variantes están en el comentario de `excepciones.c` y las
rutinas en ensamblador, en `xcasm.asm`.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`,
  `DosAllocMem`, `DosFreeMem`, `DosExecPgm` (283, solo `PADRE`),
  `DosSetExceptionHandler` (354), `DosUnsetExceptionHandler` (355),
  `DosRaiseException` (356) y `DosUnwindException` (357). Desde H7b, R3,
  también `DosCreateThread` (311), `DosWaitThread` (349) y `DosSleep` (229),
  solo `DOSEXIT_HILO`; y `DosQueryModuleHandle` (319) y `DosQueryProcAddr`
  (321), solo `LISTA`.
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
- **Variantes de H7b, R3** (D-303, 5; el detalle está en el comentario de
  `excepciones.c`):
  - `INT3`: la instrucción INT 3 con un manejador que continúa sin cambiar
    nada. `dir_off` y `eip_off` son desplazamientos respecto de la propia
    instrucción, y `reanuda_off` es el de la primera instrucción que corrió
    después. `SINMAN_INT3`, el último hijo de `PADRE`, es el caso sin
    manejador.
  - `DOSEXIT_HILO`: seis hijos con `EXIT_THREAD`, con el retorno de la función
    de un hilo y con `EXIT_PROCESS` en un proceso de dos hilos.
  - `LISTA`: el aviso y una rutina de `DosExitList`, en dos hijos. Busca la
    entrada 296 en ejecución. Es solo evidencia de ArcaOS: os2sel4 no exporta
    `DosExitList`, y su comparación queda para la spec de esa API.
  - `RETORNO`: el retorno de la entrada del EXE con un manejador registrado.
  - `DESENR_AUSENTE`: `DosUnwindException` hacia un registro que no está en la
    cadena (decisión 5 de R3). Pendiente: `HIJO_DESENR_AUSENTE`, cuando el binario
    cambie por otra razón (spec H7b).
