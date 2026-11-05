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

## Petición y liberación (R3)

- **`os2sem_pedir(hmtx, plazo)`:** 6 con un handle inválido; 105 en *owner
  died*, sin cambiar nada (D-246); libre → el hilo queda como dueño con conteo
  1; del mismo dueño → conteo + 1 hasta 65 535, y la petición 65 536 da 103
  (observado: `SEMMTX`, ArcaOS 20.45, 4 de noviembre de 2026); ocupado por
  otro con plazo 0 (`SEM_IMMEDIATE_RETURN`) → 640 sin diferir; ocupado con
  plazo indefinido (`UINT64_MAX`) → espera diferida. `plazo` finito es R4; la
  conversión del monitor (`monitor.sem_deadline`) solo envía 0 o `UINT64_MAX`
  hasta entonces.
- **`os2sem_liberar(hmtx)`:** 6; 105 en *owner died*; 288 si el hilo no es el
  dueño (también un hilo nuevo con el TID del dueño: la generación del
  registro difiere, D-219); mientras el conteo sigue sobre 0 no hace más. Al
  llegar a 0, la primera espera sale de la cola, pasa a ser dueña con conteo 1
  y recién entonces se responde su respuesta diferida (0), exactamente una
  vez. Sin esperas, el mutex queda libre.
- **Orden de despertar:** la primera espera en llegar (FIFO). Observado en
  `SEMMTX` con tres hilos de la misma prioridad (`orden`: a, b, c). Sigue
  siendo la implementación provisional de D-217, sin garantía pública.
- **Respuesta diferida:** `lib/os2sem` no conoce seL4. Recibe una `struct
  os2sem_ops` con `guardar` (difiere la petición en curso y devuelve la ficha
  con generación de D-200, o 0 con el banco lleno → 8) y `responder` (envía el
  APIRET). Cada espera guarda por valor TID, generación del registro y ficha.

Los plazos (R4) y la terminación de hilos y procesos (R5) no están en R3. Hasta
R5 nada lleva un mutex a *owner died*: la prueba del host fija ese estado a
mano.

Pruebas: `test/os2sem/` (ASan, UBSan, autonomía y una propiedad contra un
modelo de referencia con semilla fija).

Terminación de DLL (Spec S13, R1; D-250, 5; D-251, 4 y 5):
`os2sem_terminando` es el paso de la fase 1 con los hilos ya detenidos.
Descarta sin responder todas las esperas del proceso, incluida una del hilo
1, y pasa al hilo 1, con su conteo, cada mutex de otro hilo, sin *owner died*
intermedio ni despertar esperas. Los mutex del hilo 1 y los que ya estaban en
*owner died* quedan como estaban; este último caso es provisional y no está
observado. La tabla se libera en la fase 3 con `os2sem_proceso_fin`.
