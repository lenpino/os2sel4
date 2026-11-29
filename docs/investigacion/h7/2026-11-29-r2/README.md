# H7 R2: `DosExecPgm`, `DosWaitChild` y `DosKillProcess` (en curso)

Spec H7, R2 (D-286 y D-290 a D-292). Informe parcial: R2 no está cerrado.
Faltan la medición de la latencia de la carga y `scripts/ci.sh --run`.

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
| `lib/os2bloque` | 100 % | 89,3 % | 78,5 % (51 muertos, 14 sobrevivientes) | no existía |

- Cobertura total del proyecto: 86,0 % de líneas (86,1 % en R1) y 76,0 % de
  ramas (75,8 %), con 8484 líneas medidas en lugar de 8022.
- Estilo de cppcheck, que no bloquea (D-238): 275 hallazgos, 11 más que en
  R1. Son 6 `variableScope`, 2 `knownConditionTrueFalse` y
  1 `constVariablePointer` más, y 2 `redundantAssignment` nuevos, en
  `lib/os2hijos`, `lib/os2bloque`, `lib/os2exec` y el código generado.
- Agregué dos pruebas de borde que mataban mutantes reales. La primera es
  un bloque de `DosExecPgm` que llega justo a 16 384 bytes cuando la última
  lista es la vacía (D-291, 2). La segunda es `files.exists` con rutas de
  264 y 265 bytes.
- Los demás sobrevivientes de `lib/files` son los de R1, más uno
  equivalente en `files_existe` (`largo == 0` por `largo == 1`, que
  `resolver` rechaza igual). En `lib/os2hijos` y `lib/os2bloque`, los
  sobrevivientes son de las dos clases que R1 describió: bordes donde los
  dos lados dan el mismo resultado, y recorridos de tablas (`<` por `<=`)
  cuyo elemento de más cae en la misma estructura. No los convertí en
  pruebas.

## 4. `scripts/ci.sh --run` (pendiente)

`scripts/ci.sh` termina en OK: test-host, sanitizadores 25 de 25, build-A,
build-B con la imagen nueva `h7m`, análisis y arquitectura sin hallazgos
nuevos. `scripts/ci.sh --run` no está en verde. La corrida del 29 de
noviembre (`out/ci-run-20261129.log`) dio OK en run-A y falló en run-B, en
`test-s10`. Como run-B se detiene en la primera falla, corrí después cada
prueba de B que faltaba (`out/ci/resto-run-B.txt`). Hay tres fallas:

1. **`s10a` (causa de R2, corregida).** `fda7f8b` agregó `window = true` al
   servidor `os2` de `test/s10a/servers.toml`. Desde entonces, `memory`
   tiene 94 207 objetos en lugar de 96 255, y la reserva crítica de
   ranuras, derivada a mano del conteo anterior (192 510 − 104), ya no
   cabía. Recalculé el valor con la misma fórmula: 188 414 − 104 = 188 310,
   en `servers.toml`, en el README y en `test-s10a.sh`. `test-s10a.sh B`
   pasa (`resto=93207,104`). Que la ventana ocupe justo esos 2048 objetos
   es una inferencia: es el único cambio de configuración de la imagen.
2. **`QUERYMEM` en `test-s10` y `LDTD` en `test-h6b` (causa de H7 R0, sin
   corregir).** `e3cde5b` (H7 R0) agregó `s0_nombre` a
   `test/s0/lib/s0.c`, que se enlaza en todas las sondas. El objeto de
   código de cada sonda creció 12 bytes. `QUERYMEM` registra el tamaño de su
   propio objeto de código (0xFA4 en lugar de 0xF98) y `LDTD` el límite de su
   segmento de código (0x155F en lugar de 0x1553). Las referencias de ArcaOS
   son anteriores (`docs/investigacion/s0/2026-10-29c/` y la corrida dual de
   H6b). Lo verifiqué con un experimento: sin `s0_nombre`, `QUERYMEM`
   vuelve a 0xF98. Restauré `s0.c` desde una copia, y los SHA-256 de las
   sondas volvieron a sus valores. Esta falla existe desde H7 R0, que no
   corrió B («Sin corridas en B en esta ronda»).

Las demás pruebas de B pasan: s10n, s10p, s10w, sm, s13, s11, s11n, s12,
s12n, h5, h6s, h6, h6ba, h6bk y h7.
