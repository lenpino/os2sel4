# Incidencias abiertas de infraestructura y robustez

Fallos intermitentes que no pertenecen a una spec en curso. Una corrida en
verde no cierra ninguna. Cada aparición se agrega aquí con su registro, y su
corrección es una tarea aparte. Ninguna tiene una causa demostrada.

## I-1. Sonda de la IRQ del temporizador (`time`)

- **Síntoma:** `time: irq pin=2 sin interrupción en 100 ms` durante el arranque.
- **Apariciones:** primer intento de `ci.sh --run` de H7b R1 (`test-h7`, en B)
  y tercero de H7b R2 (`test-s11n`, en B). Las rutas de los registros están en
  `servers/time/README.md`.
- **Estado:** abierta. Hay una hipótesis sin verificar y una corrección acotada
  de la sonda (`8413ce3`). No ha vuelto a aparecer desde entonces.
- **Qué mirar:** si aparece `time: irq temprana descartada us=<n>`, y el valor.

## I-2. Espera del transmisor agotada (`console`)

- **Síntoma:** `consola: espera del transmisor agotada en text.write_cells`. La
  consola esperó LSR.THRE más de 10 ms (`ESPERA_TX_MAX_NS`) y la operación
  respondió `IO_ERROR`.
- **Apariciones:** los intentos 1 y 2 de `ci.sh --run` de H7b R4, el 3 de
  diciembre de 2026, en `test-h6s` (QEMU, configuración A), en los dos después
  de «H6S carga linea listo»
  (`docs/investigacion/h7b/2026-12-03-r4/os2sel4/ci-intento1.txt` y
  `ci-intento2.txt`, con la carga del Mac).
- **Verificado:**
  - el kernel y la root task de esa imagen eran idénticos a los de `2694bfd`,
    que había pasado `ci.sh --run`. H7b R4 no es la causa;
  - la misma imagen pasó 6 de 6 repeticiones después
    (`h6s-diagnostico.txt`, en la misma carpeta);
  - en una corrida normal de `test-h6s` en A, THRE está listo en la primera
    lectura: con el límite reducido a 0 en una copia temporal, la prueba pasó.
    Agotar 10 ms no es una variación del tiempo habitual;
  - pausar 0,5 s repetidas veces el puente que lee COM1
    (`scripts/h6s_puente.py`) no lo reprodujo, en un solo ensayo.
- **Estado:** abierta, sin causa conocida. Los dos fallos coincidieron con una
  carga alta del Mac, pero eso no demuestra que la carga sea la causa.
- **Qué mirar:** desde el 3 de diciembre de 2026, la línea termina con
  `us=<n>`, los µs entre la primera y la última lectura del reloj de esa espera.
  El límite y el mecanismo no cambiaron; su revisión es una tarea posterior.

## I-3. `knowledge/query/context.py` con Python y git antiguos

- **Síntoma:** en la VM de Cowork (Python 3.10.12, git 2.34.1),
  `context.py` falla con `ModuleNotFoundError: No module named 'tomllib'`
  (`scripts/revisar.py` importa `tomllib`, de Python 3.11) y, con eso
  resuelto, con «referencia de publicación ilegible», porque
  `knowledge/publication/publication_store.py` usa `git show-ref --exists`,
  que git 2.34 no tiene.
- **Aparición:** 3 de diciembre de 2026, al preparar H8 R0.
- **Rodeo usado:** un shim fuera del repositorio (`tomli` como `tomllib` y
  un envoltorio de `git` que traduce `--exists` a `--verify -q`), sin tocar
  el conocimiento publicado ni sus fuentes.
- **Estado:** corrección aplicada en el mantenimiento posterior a H8 (código
  compatible con las versiones anteriores). `tomllib` cae a `tomli` en los
  módulos que usa `context.py` (`scripts/revisar.py`,
  `knowledge/extraction/extract.py`, `knowledge/pilot/acceptance.py` y
  `knowledge/query/evaluate.py`), y `git show-ref --exists` se reemplazó por
  `Sources.ref_exists`, que usa `git show-ref --verify -q` y conserva la
  distinción entre «no existe» (2) y «error». Prueba: las seis operaciones de
  `context.py` sobre D-275 dan el mismo resultado, byte a byte, con Python
  3.15 y con Python 3.10.22, las dos con git 2.50; `knowledge/tests/test_i3.py`.
  **Falta** la prueba con git 2.34: no se pudo obtener ese git en esta sesión.
  El conocimiento publicado y sus fuentes no cambiaron.

## I-4. Estadísticas de `os2` en `h7` (B) con dos objetos de más

- **Síntoma:** en `B-h7.com2`, la línea `os2: estadisticas` después del fin
  de `EXE2BIN.EXE` (pid 30) dio `objetos=6,1` en lugar de `4,1`; la línea
  siguiente volvió a `4,1`.
- **Aparición:** `ci.sh --run --limpio` de H8 R3, el 8 de diciembre de 2026
  (`docs/investigacion/h8/2026-12-08-r3/compare-baseline-resumen.txt`).
  Una repetición con el mismo binario dio la línea de base
  (`h7-repeticion.txt`). R3 no cambió `objects`, `proc` ni `os2`.
- **Hipótesis sin verificar:** `objects` suelta los handles del hijo
  durante `proclife.exit`; si la línea de estadísticas llega antes, cuenta
  dos más. Sería un orden variable en una línea de diagnóstico, no un
  error del producto.
- **Estado:** abierta.
- **Qué mirar:** si vuelve a aparecer, en qué caso y con qué valor.

