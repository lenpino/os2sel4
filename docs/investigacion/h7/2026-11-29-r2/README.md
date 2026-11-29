# H7 R2: `DosExecPgm`, `DosWaitChild` y `DosKillProcess`

Spec H7, R2 (D-286 y D-290 a D-293). Informe de cierre de la ronda; no
empieza R3.

**Resumen.**
- `HIJOS` y `ABREEXE` dan en os2sel4 lo mismo que en ArcaOS, salvo las
  diferencias clasificadas. La búsqueda del EXE con el `PATH` del padre
  está observada en ArcaOS.
- Una carga de un hijo ocupa el bucle de `os2` 1,43 ms de mediana. El otro
  proceso pierde unos 6 ms por carga, una observación pendiente de
  caracterizar que no bloquea R2.
- `scripts/ci.sh --run` completo y en verde sobre `fdec80f`, con la
  evidencia en `os2sel4/` (sección 5).

## 1. Corrida dual de `HIJOS` del 29 de noviembre de 2026

La salida de ArcaOS está en `docs/investigacion/s0/2026-11-29/HIJOS.TXT`.
`HIJOS.EXE` tenía el SHA-256
`b034e963acda552cbcdb4ed1f2c59eed337e7637f82c6141b6320dc951bbd308`, el mismo
en ArcaOS y en la imagen `h7`. Las 70 líneas anteriores a los casos nuevos
son idénticas a las de la corrida `docs/investigacion/s0/2026-11-25b/`.

En la imagen `h7` (B, VMware Fusion, commit `d86dbe7` con los cambios de
este informe sin commit), las 93 líneas comparables de `HIJOS` coinciden con
la referencia. Las únicas diferencias son `rutas.hijo_tras_entorno` y
`rutas.hijo_modulo`: os2sel4 da `D:\HIJOS.EXE` y ArcaOS `Y:\S0\HIJOS.EXE`.
Las dos son la diferencia intencional de D-288, clasificada en
`test/s0/hijos/reglas.txt`.

### 1.1 `rutas`: el texto que sigue al bloque de entorno

- **Verificado.** El padre pasó `pName` = `HIJOS.EXE`, sin ruta. El hijo
  recibió en `pArg` el `argv0` `HIJOS.EXE`, tal como lo dio el padre. El
  texto que sigue a su bloque de entorno es `Y:\S0\HIJOS.EXE`, igual a la
  ruta que devuelve `DosQueryModuleName` (APIRET 0).
- **Consecuencia.** `cp1.inf` `toc:451` («fully qualified file
  specification») prevalece sobre `toc:453`. La semántica queda verificada
  (D-291, precisión del 29 de noviembre de 2026). `D:\<NOMBRE>` es su forma
  en os2sel4 (D-288), no un valor observado.

### 1.2 `vigente`: el entorno del padre con `pEnv` = 0

- **Verificado.** El padre cambió en su propio bloque de entorno `HIJOSVAR`
  de «0» a «1» y lanzó el hijo con `pEnv` = 0. El hijo vio «1» cuando lo
  lanzó el hilo 1 y también cuando lo lanzó un segundo hilo.
- **Consecuencia.** Con `pEnv` = 0, ArcaOS entrega el contenido actual del
  entorno del padre, también desde un segundo hilo. Esto respalda por
  observación D-290 (2), que era una inferencia (D-291, precisión del 29 de
  noviembre de 2026).

### 1.3 `entorno`: lo que el caso no muestra

El hijo ve solo el entorno dado (`HIJOSENV=1`, sin `PATH`), y el EXE se
encontró. Pero en ArcaOS `HIJOS.EXE` está en el directorio actual
(`Y:\S0`), así que el caso no muestra qué `PATH` se busca. Por eso se
agregaron `entorno_path` y `entorno_hijo_path` (`test/s0/hijos/README.md`).

En la imagen `h7`, esos casos dan lo siguiente. En `entorno_path`,
`HIJOSP.EXE` no se abre en `C:\` (110), y `DosExecPgm` lo encuentra por
`PATH=D:\` del padre (APIRET 0, resultado 31). En `entorno_hijo_path`,
`HIJOSN.EXE` no se abre en `C:\` (110), y `DosExecPgm` da 2. Ese 2 no se
compara: la imagen no tiene subdirectorios, y `HIJOSN.EXE` no está en ella.

### 1.4 `entorno_path` y `entorno_hijo_path` en ArcaOS

Corrida `docs/investigacion/s0/2026-11-29b/`, con `HIJOS.EXE`, `HIJOSP.EXE`
y `HIJOSN.EXE` de SHA-256
`4d3d771958763e5f1e45eb087ab4a714a957cb00b38614abaf8ac25570e7507d` (commit
`2f6836f`). Las 94 líneas anteriores son idénticas a las de
`docs/investigacion/s0/2026-11-29/`.

- **Verificado.** En `entorno_path`, `HIJOSP.EXE` no se abre en el
  directorio actual (110). `DosExecPgm` con un `pEnv` sin `PATH` lo
  encuentra en `Y:\S0\SUB`, que solo figura en el `PATH` del padre: APIRET
  0, resultado 31.
- **Verificado.** En `entorno_hijo_path`, `HIJOSN.EXE` no se abre en el
  directorio actual (110). `DosExecPgm` no lo encuentra en `Y:\S0\SUBN`,
  que solo figura en el `PATH` del `pEnv`: APIRET 2.
- **Consecuencia.** ArcaOS busca el EXE con el `PATH` del entorno del
  padre y no con el del `pEnv`. Esto es lo que dice la decisión 1 de R2
  (`cp1.inf`, `toc:453`), ahora también observado.
- **Comparación en B** (`out/corridas/h7/2026-11-29T130045/`, los mismos
  binarios que en la sección 1.3). `test-h7.sh B` terminó con 0: `ABREEXE`
  da 42 líneas iguales y `HIJOS` 98. El APIRET 2 de `entorno_hijo_path`
  coincide con el de os2sel4, pero no se compara, por el motivo de
  `test/s0/hijos/reglas.txt`.

## 2. Latencia de la carga del hijo en el bucle de `os2` (D-201, D-286)

Imagen `h7m` en B (VMware Fusion, una CPU), con `CARGALAT`
(`test/h7m/README.md`). `scripts/test-h7m.sh B 5` hizo 5 arranques de 30
cargas de `X` más la carga de `Q`, en total 155 cargas, sin muestras
perdidas. La VM de ArcaOS estaba en pausa (`VMState="paused"`). La salida
está en `out/corridas/h7m/2026-11-29T142534/`, que no se versiona; el
resumen se copia abajo. No se fija ningún umbral.

### 2.1 Método

- `os2` y el monitor guardan las medidas en memoria y las escriben al final
  (`OS2_MEDIDAS_DIFERIDAS`). En una primera corrida que escribía cada línea
  en el momento, escribir una línea de medida le costaba a `os2` unos 2,5 ms,
  más que la carga misma.
- Cada `DosExecPgm` y cada `DosQuerySysInfo` llevan un número de secuencia
  por proceso, y el análisis empareja por `(pid, seq)`. En otra corrida,
  dos monitores escribían a la vez, sus líneas se cortaban y el
  emparejamiento por orden daba valores negativos.
- Los instantes son de `lib/clock`, que lee el TSC sin IPC.

### 2.2 Resultados (µs, 155 cargas)

| Medida | Mínimo | Q1 | Mediana | Q3 | Máximo |
| --- | --- | --- | --- | --- | --- |
| Carga en `os2` (recepción de `exec_pgm` hasta el hilo 1 arrancado) | 1335 | 1377 | 1426 | 1456 | 1888 |
| Línea de producción `os2: execpgm`, dentro del manejador | 31 | 31 | 189 | 455 | 718 |
| Espera en la cola de `exec_pgm` | 30 | 31 | 31 | 31 | 31 |
| Carga completa (`DosExecPgm` en el invitado hasta el primer `thread_start` del hijo) | 1436 | 1520 | 1669 | 1919 | 2619 |

Partes de la carga en `os2` (µs por carga):

| Parte | Mínimo | Mediana | Máximo |
| --- | --- | --- | --- |
| `vmctl` (espacio, reservas, compromisos y ventana) | 438 | 460 | 642 |
| Resto: trabajo propio de `os2` (LX, fixups, copias) | 381 | 399 | 542 |
| `ventana` (`load_map` y `load_unmap`) | 345 | 368 | 494 |
| `objetos` (`objects.install`) | 29 | 37 | 82 |
| `task` (crear y arrancar el hilo 1) | 18 | 39 | 72 |
| `proc` (`proc.create`) | 31 | 31 | 532 |
| `hold` (`files.hold`) | 17 | 19 | 120 |
| `existe` (`files.exists`, búsqueda del EXE) | 16 | 19 | 40 |

- **`files.hold` (D-289, 5).** Cada carga hace 2 llamadas: el EXE y
  `DOSCALLS.DLL`, el único módulo que importa `CARGALAT.EXE`. Las dos
  juntas tardan 19 µs de mediana, el 1,3 % de la carga.
- **Otro proceso.** Las 2344 consultas de `Q` se atendieron con una espera
  en la cola de 6 a 31 µs (mediana 12) y una atención de 11 a 49 µs
  (mediana 13). Ninguna se envió durante una carga ni durante su línea de
  producción: B tiene una sola CPU y `os2` (prioridad 190) está por encima
  de los invitados, así que `Q` no corre mientras `os2` carga. El retraso
  se ve en el hueco entre dos envíos consecutivos de `Q`:

| Hueco entre dos consultas de `Q` | n | Mínimo | Mediana | Q3 | Máximo |
| --- | --- | --- | --- | --- | --- |
| Con una carga dentro | 150 | 7996 | 8071 | 10 062 | 10 099 |
| Sin carga | 2189 | 1536 | 1999 | 2000 | 4001 |
| Retraso estimado (con carga − mediana sin carga) | 150 | 5997 | 6071 | 8063 | 8099 |

### 2.3 Verificado, inferido y desconocido

- **Verificado** (resumen de la corrida): una carga ocupa el bucle de `os2`
  1,43 ms de mediana. La carga completa, vista desde el invitado, dura
  1,67 ms de mediana. Cada carga hace 2 llamadas a `files.hold`, que tardan
  19 µs. `vmctl`, la ventana de carga y el trabajo propio de `os2` suman el
  86 % de la carga.
- **Verificado:** el otro proceso pierde unos 6 ms de mediana por cada carga
  que encuentra. Eso es más que la carga misma: el hueco incluye todo el
  ciclo de `EXEC_SYNC`.
- **Inferido:** los 6 ms se reparten entre la carga en `os2` (1,4 ms), la
  línea de producción `os2: execpgm`, el hijo `X` que corre y termina, el
  fin del proceso en `proc` y `os2` con sus líneas de COM2 (`proc: fin`,
  `os2: fin` y `os2: estadisticas`, esta última solo en imágenes de
  prueba), y el padre. No los medí por separado.
- **Inferido:** escribir en COM2 domina los costos fuera de la carga. Una
  línea de medida de unos 230 caracteres le costó a `os2` entre 2,0 y
  4,0 ms.
- **Desconocido:** por qué muchos valores caen en múltiplos de unos 31 µs
  (la espera de `exec_pgm`, `proc`, el mínimo de la línea de producción) y
  de unos 2 ms (los huecos, la escritura en COM2). Coincide con lo que
  D-201 registró en S10 R3 (incrementos de 62,5 µs en QEMU y
  `KernelTimerTickMS = 2`), pero no verifiqué el mecanismo.
- **Desconocido:** cómo se comporta con más de una CPU, donde otro proceso
  sí podría esperar en la cola de `os2` durante una carga.

## 3. Calidad (SQ)

Métricas con `scripts/metricas.sh --previous out/calidad/metricas-h7-r1.json`
(cierre de R1). La cobertura de `out/cobertura` era del 24 de noviembre y no
tenía `lib/os2hijos` ni `lib/os2bloque`; la regeneré antes de la mutación.

| Módulo | Cobertura de líneas | Cobertura de ramas | Mutación R2 | Mutación R1 |
| --- | --- | --- | --- | --- |
| `lib/files` | 98,4 % (98,3 %) | 93,0 % (92,9 %) | 79,4 % (127 muertos, 33 sobrevivientes) | 79,5 % (124 muertos, 32 sobrevivientes) |
| `lib/os2hijos` | 99,0 % | 92,2 % | 87,4 % (76 muertos, 11 sobrevivientes) | no existía |
| `lib/os2bloque` | 100 % | 89,3 % | 83,1 % (54 muertos, 11 sobrevivientes) | no existía |

- Cobertura total del proyecto: 86,0 % de líneas (86,1 % en R1) y 76,0 % de
  ramas (75,8 %), con 8484 líneas medidas en lugar de 8022.
- Estilo de cppcheck, que no bloquea (D-238): 275 hallazgos, 11 más que en
  R1. Son 6 `variableScope`, 2 `knownConditionTrueFalse` y
  1 `constVariablePointer` más, y 2 `redundantAssignment` nuevos, en
  `lib/os2hijos`, `lib/os2bloque`, `lib/os2exec` y el código generado.
- `lib/files`: agregué la prueba de `files.exists` con rutas de 264 y 265
  bytes (`FILES_RUTA_MAX`). Los demás sobrevivientes son los de R1, más uno
  equivalente en `files_existe`: `largo == 0` por `largo == 1`, que
  `resolver` rechaza igual.
- `lib/os2hijos`: los 11 sobrevivientes son de las dos clases que R1
  describió. Son bordes donde los dos lados dan el mismo resultado, y
  recorridos de tablas (`<` por `<=`) cuyo elemento de más cae en la misma
  estructura. No los convertí en pruebas.

### 3.1 Sobrevivientes de `lib/os2bloque` (D-290, 1)

Revisé los 15 sobrevivientes iniciales contra la validación de
terminadores, límites, tamaños y desbordamientos. Cinco mostraban un riesgo
real, y les agregué pruebas (el punto 1 en `542d65e` y los demás en `75d59a8`):

1. Un bloque que llega justo a 16 384 bytes cuando la última lista es la
   vacía `\0\0` (línea 47, `cap - *len < 2`).
2. La vuelta en 2^32 después de un trozo de 1 byte (línea 21,
   `hecho != 0`). El mutante terminaba igual en `FALLA`, pero antes leía
   4096 bytes del invitado desde la dirección 0. La prueba exige una sola
   lectura.
3. Un cero viejo del búfer justo después de un trozo (línea 30, `k < trozo`).
   El mutante lo tomaba como terminador sin haberlo leído del invitado.
4. Un bloque sin terminador dentro de sus n bytes (línea 85, `i < n`). El
   mutante leía `b[n]`; con un búfer de tamaño exacto, ASan lo detecta.
5. `XATH=` no coincide con `PATH`. No mata un mutante de la lista, pero
   comprueba que la búsqueda compare el primer byte del nombre.

Los 11 sobrevivientes que quedan no comprometen la validación:

| Línea | Mutante | Por qué no hay riesgo |
| --- | --- | --- |
| 21 | `a < addr` por `<=` | `a == addr` es imposible con `0 < hecho < 2^32`. |
| 26 | `trozo > cap - *len` por `>=` | Con igualdad, `trozo` queda con el mismo valor. |
| 62 | `cap < 4` por `<=` | Con `cap == 4`, el original da `LARGO` sin leer, igual que el mutante. |
| 97 | `n < 4` por `<=` | Con `n == 4`, el original rechaza el bloque sin leer más allá de `n`. |
| 105 y 111 | `== 0` por `== 1` | Una lista mide al menos 2 bytes. Si no tiene terminador, tampoco lo tienen las partes siguientes, y el bloque se rechaza igual. |
| 134 | `i < env_len` por `<=` | Con `i == env_len`, el bucle interno no lee y la función devuelve 0. |
| 135 | `j < env_len` por `<=` | Solo leería `env[env_len]` en una lista sin terminador; `os2bloque_variable` recibe siempre listas validadas por `os2bloque_leer`. |
| 139 | `nombre[k] != 0` por `!= 1` | El bucle se detiene igual, porque dentro de la cadena `env` no tiene ceros. |
| 139 y 141 | `i + k < j` por `<=` | Con `i + k == j`, `env[j]` es el cero final, que no coincide con un byte del nombre ni con «=». |

## 4. `scripts/ci.sh --run`

La primera corrida del 29 de noviembre (`542d65e`) falló en run-B. Como
run-B se detiene en la primera falla, corrí después cada prueba de B que
faltaba. Hubo tres fallas, todas resueltas:

1. **`s10a` (causa de R2).** `fda7f8b` agregó `window = true` al servidor
   `os2` de `test/s10a/servers.toml`. Desde entonces `memory` tiene 94 207
   objetos en lugar de 96 255, y la reserva crítica de ranuras, derivada a
   mano del conteo anterior, ya no cabía. Recalculé el valor con la misma
   fórmula del archivo: 188 414 − 104 = 188 310 (`542d65e`). Que la ventana
   ocupe justo esos 2048 objetos es una inferencia: es el único cambio de
   configuración de la imagen.
2. **`QUERYMEM` (`test-s10`) y `LDTD` (`test-h6b`) (causa de H7 R0).**
   `e3cde5b` agregó `s0_nombre` a `test/s0/lib/s0.c`, y el código de cada
   sonda creció 12 bytes. Las dos sondas registran el tamaño de su propio
   código. Lo verifiqué con un experimento: sin `s0_nombre`, `QUERYMEM`
   vuelve a 0xF98. Con la opción a aprobada, el usuario corrió `S0 QUERYMEM
   LDTD` en ArcaOS con los binarios actuales
   (`docs/investigacion/s0/2026-11-29c/`, con los binarios y sus SHA-256).
   Frente a las referencias anteriores, las únicas diferencias son los
   12 bytes y lo que se deriva de ellos: en `QUERYMEM`, `t0_cb`, `t1_off` e
   `interno_cb` pasan de 0xF98 a 0xFA4, y `t1_cb` de 0xF068 a 0xF05C (lo que
   queda hasta 64 KB); en `LDTD`, `codigo32 lsl` y `sel_000F lsl` pasan de
   0x1553 a 0x155F. Las seis variantes de `QUERYMEM` no cambian, y `LDTD` y
   `LDTD-SEGUNDA` dan las mismas líneas (D-278, 2). No cambié las sondas ni
   agregué desviaciones (`fdec80f`).

La corrida de cierre, sobre `fdec80f` sin cambios pendientes, terminó en
OK: test-host, sanitizadores 25 de 25, build-A, build-B, análisis y
arquitectura sin hallazgos nuevos, run-A y run-B con sus 27 pruebas. La VM
de ArcaOS estaba en pausa (`VMState="paused"`).

## 5. Evidencia versionada (D-293)

`os2sel4/` tiene la evidencia de la corrida de cierre (`out/` no se
versiona):

- `com1.log`, `serial.log`, `comparacion.txt`, `commit.txt` y `sha256.txt`
  de `test-h7`: `ABREEXE` con 42 líneas iguales y `HIJOS` con 98, con la
  imagen, el kernel, la root task y las tres sondas.
- `s10/` y `h6b/`: COM1, COM2, comparación, commit y SHA-256 de las
  pruebas que usan las referencias regeneradas (`QUERYMEM` con 142 líneas
  iguales y `LDTD` con 235).
- `ci-resumen.txt`: el resumen de `scripts/ci.sh --run`.

Las salidas de ArcaOS que sostienen la ronda están en
`docs/investigacion/s0/2026-11-29/`, `2026-11-29b/` y `2026-11-29c/`.

## 6. Mejoras posteriores (D-293, fuera de H7)

- Generar `critical_slots` de las imágenes con su fórmula desde
  `servers.toml`, en lugar de escribir el número a mano. Habría evitado la
  falla de `s10a`.
- Comparar los campos de tamaño del propio binario por su relación con la
  cabecera LX de ese binario, como D-278. Habría evitado que `QUERYMEM` y
  `LDTD` dependieran de los 12 bytes de `s0_nombre`.

## 7. Pendiente fuera de R2

- Los ~6 ms que pierde el otro proceso por carga (sección 2.3) quedan como
  observación pendiente de caracterizar; no bloquean R2 (aceptado el 29 de
  noviembre de 2026).
