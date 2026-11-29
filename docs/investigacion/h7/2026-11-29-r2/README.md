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
