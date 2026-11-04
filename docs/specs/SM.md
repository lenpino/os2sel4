# Spec SM: semáforo mutex del hito 5

- Estado: aprobada para implementar (26 de octubre de 2026); se implementa
  después de cerrar SQ (D-230). Actualizada el 3 de noviembre de 2026 con lo
  que dejó SQ (D-244).
- Depende de: SK (nomenclatura `kal42`, D-214: `time.alarm` es de la capa
  `kal42`), S10 (hilos, `DosWaitThread`, `task.stop_thread`, reutilización
  de ranuras, épocas), ST (`time`, `lib/clock`, `lib/os2tick`) y S9
  (respuesta diferida, `callers`). Desbloquea: el mutex de D-139 para
  `hito5.exe`.
- Decisiones aplicables: D-51, D-92, D-101, D-111, D-113, D-115, D-116,
  D-121, D-124, D-139, D-186, D-192, D-198, D-200, D-201, D-207 a D-210,
  D-214, D-215, D-216 a D-219, D-230 a D-233, D-235, D-238, D-239, D-243 y
  D-244.

SM implementa el semáforo mutex privado de OS/2 en la fachada `os2sem` del
servidor OS/2, con esperas por respuesta diferida y plazos atendidos por una
alarma neutral de `time`.

## Decisiones

| ID | Resumen |
| --- | --- |
| D-216 | Spec propia; orden SK → S10 → SM → S11; cinco APIs, incluida `DosQueryMutexSem`; sonda `SEMMTX`. |
| D-217 | Tabla de HMTX propia en el servidor OS/2; respuesta diferida; mutex recursivo; FIFO solo provisional. |
| D-218 | Plazos: cuadrícula de D-215 provisional; `time.alarm` con una ranura por servidor; reglas contra alarmas obsoletas; exactamente una resolución por espera. |
| D-219 | Objeto, handle y propiedad separados; terminación de hilos y procesos; nombres y `DC_SEM_SHARED` → 50 como desviación temporal. |
| D-244 | Calidad en SM: `os2sem` entra en la mutación; métricas y mutación en R6 con propuesta de umbrales; `seL4_Signal` de `time.alarm` por una fachada de `lib/transport-sel4`; independencia del ABI; corrida larga por punto de detención. |

Relación con OS/2 PPC: coincide en la ubicación (componente del servidor
OS/2 al que DOSCALLS llega por IPC) y en la tabla de handles propia; difiere
en el hilo de plazos (aquí, alarma de `time`) y no adopta los semáforos RAM
(ver la sección «Semáforo mutex del hito 5» en `docs/decisiones.md`). Si al
implementar aparece otra discrepancia con OS/2 PPC, **detente y pregunta**
(D-186).

Independencia del ABI y de la arquitectura (D-186, precisión del 1 de
noviembre; D-244, 4): el modelo interno de `os2sem` (objeto, handle,
propiedad, esperas y plazos) y `time.alarm` no dependen del ABI de 32 bits ni
de x86, y deben poder reutilizarse en una API OS/2 de 64 bits. Lo específico
de ese ABI (`ulTimeout` de 32 bits y la forma del HMTX) queda en
`monitor.sem_deadline` y en la traducción del mapa. No se presume que toda la
adaptación futura se limite a esas dos piezas: si una solución de SM la
dificulta, se dice en el informe del requisito.

## Objetivo y alcance

- **Incluye:** `time.alarm` (IDL, servidor `time`, cap de notificación por
  servidor cliente y entrega en `lib/srvloop`); servicio `os2sem` en
  `idl/os2/` y su fachada en el servidor OS/2; `DosCreateMutexSem`,
  `DosRequestMutexSem`, `DosReleaseMutexSem`, `DosCloseMutexSem` y
  `DosQueryMutexSem` en el mapa y en DOSCALLS; conversión de plazos en el
  monitor; terminación de hilos y procesos con mutex; sonda dual `SEMMTX`
  (S0, grupo H).
- **Excluye:** `DosOpenMutexSem`, semáforos de evento y *muxwait*, nombres
  (`\SEM32\`) y `DC_SEM_SHARED` (50, D-219), semáforos RAM de OS/2 PPC,
  `DosStartTimer` y `DosAsyncTimer`, vía rápida local en DOSCALLS (D-115),
  señales (95 sin productor), `DosKillThread` y `DosSetPriority`.

## Modelo

### `time.alarm` (D-218)

| Operación | Entrada | Salida | Estados |
| --- | --- | --- | --- |
| `alarm` | `instant` | — | `OK`, `ACCESS_DENIED` |

- `callers = ["personality"]` en `idl/core/time.toml`. Una ranura por
  servidor cliente (por id de servidor); cada llamada reemplaza la alarma
  vigente de ese servidor; `instant` = 0 la cancela; un instante ya pasado
  señala de inmediato. La operación responde siempre sin diferir.
- Al vencer, `time` señala la notificación del servidor cliente con una cap
  con badge que la root task le entrega al arrancar (generada por `stubgen`
  para cada servidor que pueda llamar a `alarm`). El bit de la notificación
  lo fija la implementación y se documenta en `servers/time/README.md`.
- `lib/srvloop` entrega ese bit a un gancho del servidor (por ejemplo,
  `srv_on_alarm()`), sin cambiar el demultiplexor; un servidor sin gancho no
  puede declararse cliente de `alarm` (`stubgen` lo comprueba si es posible;
  si no, se documenta).
- `time` no guarda estado por proceso para las alarmas: `proclife.exit` no
  cambia. Capacidad: tantas ranuras como servidores.
- La señal no usa `seL4_Signal` directamente en `servers/time`: pasa por una
  fachada mínima de `lib/transport-sel4`, el módulo que A3 autoriza para las
  primitivas de IPC y notificación (D-232, D-239, D-244). La fachada solo
  señala la cap; no agrega colas, hilos, reintentos ni sincronización. El
  servidor de prueba de R1 la usa igual.
- Nombres (D-214): stub `kal42_ipc_time_alarm`; lo escrito a mano, `kal42_`.

### Servicio `os2sem` (D-217)

`idl/os2/os2sem.toml` (fachada OS/2; nombres de la fachada, no `kal42`).
Clientes: hilos OS/2, por el monitor.

| Operación | Entrada | Salida | Notas |
| --- | --- | --- | --- |
| `create_mutex` | `named` (u32: puntero de nombre no nulo), `attr`, `owned` | `hmtx` | Valida `attr`; `named` ≠ 0 o `DC_SEM_SHARED` → 50 |
| `close_mutex` | `hmtx` | — | 6, 301; en *owner died*, 0 (D-246) |
| `request_mutex` | `hmtx`, `deadline` (`instant`) | — | `deferred = true`; 6, 103, 105, 640 |
| `release_mutex` | `hmtx` | — | 6, 105, 288 |
| `query_mutex` | `hmtx` | `pid`, `tid`, `count` | 6, 105; escribe solo los campos de D-246 (4) |

- El monitor no lee el nombre: pasa solo si el puntero es nulo. El HMTX y
  las salidas de `query_mutex` se escriben en un tramo de época posterior a
  la respuesta (D-207).
- `deadline` con valores reservados: 0 = inmediato (`SEM_IMMEDIATE_RETURN`),
  `UINT64_MAX` = indefinido (`SEM_INDEFINITE_WAIT`); cualquier otro valor es
  un plazo absoluto. 0 no puede ser un plazo real (el arranque ya pasó).
- Traducción a APIRET en el mapa con su fuente en `docs/fuentes.md`. El
  50 de nombres y `DC_SEM_SHARED` se comenta en `api/doscalls.toml` como
  **desviación temporal de os2sel4, no semántica IBM** (D-219).

### Conversión del plazo en el monitor (D-218)

- Conversión nueva `monitor.sem_deadline` en la tabla cerrada de `stubgen`
  (`CONVERSIONES`, como `monitor.tick_deadline` de E1): `ulTimeout` u32 →
  `instant`; 0 → 0; `0xFFFFFFFF` → `UINT64_MAX`; otro valor →
  primer instante representable por el reloj que no sea anterior a
  `ahora + n` ms, sin redondear al tic (D-247; no es la regla de `DosSleep`
  de D-215). Fallo del reloj o desborde: camino de error interno de D-92,
  como en E1.
- D-247 es una decisión de implementación compatible con lo observado en
  `SEMMTX`, no una caracterización exhaustiva de ArcaOS.

### Fachada `os2sem` en el servidor OS/2 (D-217 a D-219)

- **Tabla por proceso:** `os2_max_sems` entradas (nuevo en `[limits]` de
  `idl/servers.toml`; valor inicial lo fija la implementación y se informa);
  agotada → 290. HMTX opaco con índice y generación (D-113), distinto de los
  HFILE de `objects` (D-124). El valor visible se compara con `SEMMTX`; si la
  forma importa, se pregunta antes de cambiarla.
- **Objeto:** dueño (TID, generación del registro del hilo) o ninguno;
  conteo recursivo; estado *owner died*; cola de esperas. Cada espera guarda
  por valor (TID, generación, ficha con generación de D-200, plazo). Nunca
  punteros a registros de hilos (D-219).
- **Adquisición:** libre → dueño con conteo 1, respuesta 0; del mismo dueño →
  conteo + 1 (65 535 como máximo; más → 103, provisional); ocupado y
  `deadline` = 0 → 640 sin diferir; ocupado y otro plazo → espera diferida.
- **Liberación:** solo el dueño (otro → 288). Si el conteo llega a 0: el
  servidor lee `clock_now`, responde 640 a las esperas vencidas que encuentre
  y entrega el mutex a la primera espera elegible no vencida (FIFO
  provisional, D-217), a la que responde 0 con conteo 1; cada espera resuelta
  sale de la cola y de los plazos **antes** de responder.
- **Alarma (D-218, regla 3):** en `srv_on_alarm()`: leer `clock_now`,
  resolver todas las esperas vencidas (640) y después armar
  `time.alarm` con el plazo pendiente más próximo de todos los procesos, o
  cancelarla con 0 si no queda ninguno. También se recalcula al retirar una
  espera por cualquier motivo. Una notificación sin esperas vencidas no
  tiene efecto. Se evita la llamada si el plazo más próximo no cambió.
- **Cierre:** `close_mutex` con dueño o con esperas → 301 (casos exactos
  según `SEMMTX`); sin ellos, quita el handle y destruye el objeto (en SM
  tiene una sola referencia).
- **Owner died (D-246):** al terminar el dueño (`EXIT_THREAD`, D-210 paso
  3, o fin del proceso), cada mutex que posee pasa a *owner died* hasta su
  cierre. Todas sus esperas se resuelven con 105, exactamente una vez: salen
  de la cola y de los plazos, la alarma se recalcula y no quedan fichas
  pendientes. Nadie adquiere la propiedad. En ese estado `request_mutex`,
  `release_mutex` y `query_mutex` responden 105 sin cambiar el estado. El
  PID, el TID y el conteo 1 del dueño muerto se guardan por valor como dato
  histórico, sin referencia al registro del hilo. `close_mutex` → 0
  (observado). El registro del hilo mantiene la lista de
  mutex que posee para no recorrer todas las tablas.
- **Salidas de `query_mutex` (D-246, 4, precisada):** libre → PID y TID sin
  tocar, conteo 0; 6 → ninguna salida escrita; 105 → datos del dueño muerto
  y conteo 1.
- **Punteros inválidos (D-248):** `DosCreateMutexSem` y `DosQueryMutexSem`
  declaran `on_bad_pointer = "exception"` (`XCPT_ACCESS_VIOLATION`). Las pruebas usan centinelas en las
  tres salidas.
- **Hilo detenido mientras espera (D-219, 4; D-208, paso 2):** la espera sale
  de la cola, su plazo se retira, la alarma se recalcula y la ficha se libera
  con `gen_defer_drop` si sigue pendiente. En el alcance de SM un hilo que
  espera solo se detiene por el fin de su proceso, pero el camino se
  implementa y se prueba en el host igual.
- **Fin del proceso (D-219, 5):** cuando `proc.terminate` responde (D-198),
  la personalidad libera la tabla del proceso, sus objetos, esperas y
  plazos, libera sin responder sus fichas (D-209) y recalcula la alarma.
- **Reutilización de TID:** como dueño y esperas se comparan con la
  generación del registro del hilo, un hilo nuevo con el mismo TID no
  hereda propiedad, espera ni respuesta: su `release_mutex` da 288, salvo
  que el mutex esté en *owner died*, que da 105 (D-246).

### Sonda `SEMMTX` (enmienda de S0, grupo H)

Dual, en `test/s0/` y `S0.CMD`. Registra, con los nombres de caso y el
formato de las sondas anteriores:

1. Valores de HMTX de varios `DosCreateMutexSem` y tras cerrar y crear.
2. `fState` = TRUE: dueño y conteo con `DosQueryMutexSem`.
3. Anidamiento: 65 535 peticiones del dueño y la siguiente (¿103?); conteo
   en `Query`; liberaciones hasta 0.
4. `DosReleaseMutexSem` de un hilo que no es dueño y sobre un mutex libre.
5. `DosCloseMutexSem`: libre; con dueño (el propio y otro hilo); con
   esperas; handle cerrado dos veces.
6. *Owner died*: hilo dueño que termina sin esperas y con dos esperas; qué
   código recibe cada una, quién queda como dueño, el conteo y `Query` antes
   y después, y el código de `DosCloseMutexSem` al final (D-246, 6).
7. Hilo 1 que sale siendo dueño, con otro hilo esperando (si el proceso
   sigue, D-210).
8. Orden de despertar con tres hilos de la misma prioridad que esperan en
   orden conocido; en ArcaOS, además, con prioridades distintas
   (`DosSetPriority`): este caso es solo informativo (os2sel4 no implementa
   `DosSetPriority`) y lleva regla `excluir` con D-217 citada.
9. Plazos: `DosRequestMutexSem` con 0, 1, 10, 31, 32 y 100 ms sobre un mutex
   ocupado; diferencia de `QSV_MS_COUNT` (múltiplo de T y comparación con
   `DosSleep`, como en `TIEMPO`).
10. Carrera entre liberación y plazo: un hilo libera aproximadamente cuando
    vence el plazo de otro, repetido al menos 200 veces con desfases
    distintos; cada espera termina exactamente una vez, con 0 (y `Query`
    muestra al que espera como dueño) o con 640 (y no es dueño); nunca
    ambos.
11. Espera vencida seguida de reutilización del TID: el hilo que esperaba
    recibe 640 y termina; se crea otro hilo con el mismo TID; al liberarse
    el mutex el hilo nuevo no queda como dueño; un hilo dueño que termina y
    cuyo TID se reutiliza: `DosReleaseMutexSem` del hilo nuevo da 288.
12. Nombre y `DC_SEM_SHARED`: en ArcaOS se registran sus códigos; en
    os2sel4 dan 50 (regla `desvio` con D-219 citada).

- Ordinales y firmas de las cinco APIs, `DC_SEM_SHARED`,
  `SEM_IMMEDIATE_RETURN`, `SEM_INDEFINITE_WAIT` y los códigos 6, 8, 87, 103,
  105, 123, 285, 288, 290, 301 y 640: fila en `docs/fuentes.md` antes de
  usarlos (`cp1.inf`, «Return Value» de cada API; el registro del 26 de
  octubre ya verificó los de `Request`, `Release`, `Query` y `Close`).

## Pruebas

- **Host:**
  - `os2sem` con backend simulado (reloj, alarma y respuestas): todas las
    reglas del modelo; propiedad de exactamente una resolución por espera
    con intercalaciones aleatorias de petición, liberación, vencimiento,
    notificación obsoleta y retiro de esperas (al menos 10⁵ secuencias con
    semilla fija); la alarma armada coincide siempre con el plazo pendiente
    más próximo o está cancelada; reutilización de TID; fin de proceso sin
    fichas ni plazos residuales.
  - `time`: `alarm` (reemplazo, cancelación, instante pasado, una ranura por
    servidor) con reloj simulado.
  - `stubgen`: `os2sem`, `monitor.sem_deadline` (valores reservados y
    rechazos), `callers` de `alarm`, `os2_max_sems`.
- **Segundo cliente de `time.alarm` (D-101):** un servidor de prueba con
  `personality = true` en una imagen de prueba (como la personalidad de
  prueba de S5): arma, reemplaza y cancela alarmas y mide el retraso de la
  señal con `lib/clock` (se informa).
- **B, `semtest`:** cuatro hilos incrementan 10 000 veces cada uno un
  contador compartido dentro de un mutex; el total es exacto; además,
  anidamiento, 288, 301, 640 inmediato y con plazo, *owner died*, 290 al
  agotar `os2_max_sems`, cierre del proceso con un hilo esperando (sin fichas
  ni alarmas residuales en COM2) y los casos 10 y 11 de `SEMMTX`.
- **Comparación dual** de `SEMMTX` con la referencia de ArcaOS.
- **Regresión:** `scripts/ci.sh --run` y `scripts/compare-baseline.py`
  contra `out/baseline-SM`.

### Calidad del código (SQ, D-244)

- **N1:** el código nuevo compila con `-Wall -Wextra -Werror` y pasa
  `fanalyzer`, `cppcheck`, los sanitizadores de las pruebas del host y las
  reglas A1 a A8.2. Una excepción nueva en cualquiera de las listas requiere
  decisión: detente y pregunta (D-232, D-238).
- **N2:** la fachada `os2sem` entra en los módulos críticos de `mutar.sh`. Sus
  pruebas deben verificar que cada espera se resuelve exactamente una vez,
  incluidas las competencias entre liberación, vencimiento y cancelación.
- **N3:** no hay revisión independiente (D-243).
- **Validación:** una corrida larga (`ci.sh --run`) por punto de detención, y
  otra si un cambio posterior invalida su resultado.

## Requisitos

0. **R0. Línea base, fuentes y sonda.** `scripts/ci.sh --run` sobre el último
   commit (cierre de SQ, `bf23e6c` o posterior) y copia de `out/ci/serial` en `out/baseline-SM/`, con
   el commit. Después, las filas de `docs/fuentes.md` y la sonda `SEMMTX` en
   `test/s0/` y `S0.CMD` (grupo H). Avisa cuando esté en la carpeta
   compartida para correrla en ArcaOS. Los resultados se revisan en la
   conversación antes de R3; hasta entonces rigen los valores provisionales
   de D-217 a D-219.
1. **R1. `time.alarm`** con sus pruebas del host, la cap de notificación, el
   gancho de `lib/srvloop` y el segundo cliente.
2. **R2. `os2sem`: tabla, `DosCreateMutexSem`, `DosCloseMutexSem` y
   `DosQueryMutexSem`**, con `os2_max_sems` y el 50 de D-219.
3. **R3. `DosRequestMutexSem` y `DosReleaseMutexSem` sin plazo finito** (0 y
   −1): respuesta diferida, anidamiento, liberación y *owner died*, con lo que
   decida la revisión de `SEMMTX`.
4. **R4. Plazos:** `monitor.sem_deadline`, alarma y reglas de D-218, con la
   prueba de exactamente una resolución en el host y el caso 10 en B.
5. **R5. Terminación:** `EXIT_THREAD` del dueño, hilo detenido mientras
   espera, fin del proceso y reutilización de TID (caso 11).
6. **R6. Cierre:** `ci.sh --run`, comparación con `out/baseline-SM`,
   README de `servers/os2` y `servers/time`, `docs/arquitectura.md`,
   «Resultado» (incluido el retraso de la alarma y la comparación de
   `SEMMTX`). Además, `scripts/metricas.sh --previous` contra el cierre de SQ
   y `scripts/mutar.sh` con `os2sem` incluido: resultados por módulo, con
   mutantes muertos, sobrevivientes, inválidos, equivalentes y código sin
   cobertura, y una propuesta de umbrales de alerta de N2 para decidir
   (D-233, D-244). *Detención:* esa propuesta, antes de registrar umbrales.

## Criterios de aceptación

1. Las pruebas del host pasan, incluida la propiedad de exactamente una
   resolución por espera.
2. `semtest` y el segundo cliente de `time.alarm` pasan en B (y en A lo que
   no requiere VT-x).
3. La comparación dual de `SEMMTX` coincide, salvo desviaciones
   documentadas con regla `desvio` o `excluir` y decisión citada.
4. Ninguna ficha, espera ni alarma queda pendiente tras terminar un hilo o
   un proceso (contadores en COM2 al final de `semtest`).
5. `scripts/ci.sh --run` termina con `ci: OK`.
6. N1 en verde sin excepciones nuevas no decididas, y el informe de N2 de R6
   con la propuesta de umbrales (D-244).

## Regresión

- COM1 idéntico salvo la sonda `SEMMTX` y la imagen de `semtest`.
- COM2: se admiten, documentadas en el encabezado del comparador, las líneas
  nuevas de `time` (alarma) y las mediciones. Toda otra diferencia: detente y
  pregunta.

## Riesgos y preguntas abiertas

- **Cuantización de plazos:** resuelta por D-247.
- **Owner died:** resuelto por D-246 y su precisión (segunda corrida del
  grupo H, 4 de noviembre de 2026). Punteros inválidos: D-248.
- **Orden de despertar:** si ArcaOS muestra una política distinta de FIFO
  con prioridades iguales, se registra antes de R3.
- **Forma del HMTX:** si una aplicación pudiera depender de ella, se
  pregunta antes de cambiar la representación.

## Decisiones de implementación aceptadas

(Se completa al cerrar SM.)

## Resultado

(Se completa al cerrar SM.)
