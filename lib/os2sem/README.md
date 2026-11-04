# lib/os2sem

Semáforos mutex privados de la personalidad OS/2 (Spec SM; D-216 a D-219,
D-246). C neutro, sin seL4: el servidor OS/2 lo llama y las pruebas del host
lo llaman directamente. La CMake lo llama `os2sem`, sin prefijo, para no
agregar un nombre más a las excepciones de la regla de nombres `kal42`.

| Archivo | Contenido |
| --- | --- |
| `os2sem.h` | Tipos (`os2sem_quien`, `os2sem_entrada`, `os2sem_proceso`, `os2sem`) y las funciones de R2: `os2sem_crear`, `os2sem_cerrar` y `os2sem_consultar`. |
| `os2sem.c` | Código neutro, sin símbolos externos. |

## Modelo (R2)

- **Tabla por proceso:** `os2_max_sems` entradas (`GEN_OS2_MAX_SEMS`, valor
  inicial 64 en `[limits]` de `idl/servers.toml`) para cada ranura de proceso
  de la personalidad. Agotada, `DosCreateMutexSem` da 290. Una tabla se
  limpia cuando la ranura la usa por primera vez un procid distinto del
  anterior, de modo que ningún handle pasa al proceso siguiente.
- **HMTX:** opaco, `(generación << 16) | (índice + 1)` (D-113, D-217). La
  generación de una entrada crece cada vez que se reutiliza, así que un handle
  cerrado no vuelve a ser válido. La forma numérica no se promete al invitado.
  ArcaOS usa otra (`0x00010000` + índice, sin generación); `SEMMTX` no compara
  los valores.
- **Quién es dueño:** PID, TID de OS/2 y generación del registro del hilo,
  guardados por valor; nunca un puntero a un registro de hilo (D-219, 2). En
  *owner died* esos datos y el conteo 1 quedan como historia (D-246, 3).
- **Objeto y handle:** en SM el objeto tiene una sola referencia, la del handle
  de su proceso, así que viven en la misma entrada. Si el hito 6 agrega
  referencias compartidas, se separan (D-219, 1).
- **`os2sem_crear`:** 87 si `flAttr` trae un bit distinto de `DC_SEM_SHARED`;
  50 con un nombre o con `DC_SEM_SHARED` (desviación temporal de os2sel4, no
  semántica IBM; D-219, 6); 290 con la tabla llena; con `fState` distinto de
  cero el hilo que llama queda como dueño con conteo 1. En todo error la
  salida es el valor que traía el invitado (`hmtx_in`).
- **`os2sem_cerrar`:** 6 con un handle inválido (también uno ya cerrado), 301
  con dueño, 0 libre o en *owner died* (observado, precisión de D-246).
- **`os2sem_consultar` (D-246, 4, con su precisión del 4 de noviembre de
  2026):** libre → PID y TID sin tocar y conteo 0; handle inválido (6) →
  ninguna salida escrita; *owner died* (105) → PID y TID del dueño muerto y
  conteo 1. «Sin tocar» es devolver el valor de entrada (`pid_in`, `tid_in`,
  `count_in`), porque el invitado ya lo tenía. Las pruebas usan centinelas en
  las tres salidas.

`DosRequestMutexSem` y `DosReleaseMutexSem` (R3), los plazos (R4) y la
terminación (R5) no están en R2. Hasta R5 nada lleva un mutex a *owner died*:
la prueba del host fija ese estado a mano.

Pruebas: `test/os2sem/` (ASan, UBSan, autonomía y una propiedad contra un
modelo de referencia con semilla fija).
