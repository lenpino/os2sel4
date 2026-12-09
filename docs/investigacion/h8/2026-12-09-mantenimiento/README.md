# Mantenimiento pos-H8: I-3 y pendientes 5, 9 y 16

Necesito que revises el resultado y que decidas cómo se hace la prueba de
I-3 con git 2.34 (sección 2). Todo lo demás está hecho y en verde.

**Resumen.** `scripts/ci.sh --run` terminó con «ci: OK», y la fase
automática de `h8i` ya corre en `run-B`. COM1 es igual a la línea de base,
salvo los prefijos de `h6s` ya aceptados. Las seis operaciones de
`context.py` sobre D-275 dan el mismo resultado antes y después del cambio,
con Python 3.15 y con Python 3.10. Falta probarlas con git 2.34.

- Fecha: 9 de diciembre de 2026. Pedido: el mantenimiento pos-H8 (sin hito
  ni decisiones de arquitectura). Pendientes: los del cierre de H8
  (`../2026-12-08-r6/README.md`). Incidencia: I-3 de `docs/incidencias.md`.
- Commits: `0ca02df` (I-3), `425032d` (pendiente 5), `a215062` y `23e5f82`
  (pendiente 16) y `e885b35` (pendiente 9).
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia; **[INF]**
  es lo que infiero.

## 1. Qué cambió

| Pendiente | Archivos | Cambio |
| --- | --- | --- |
| I-3 | `knowledge/validation/storage.py`, `publication_store.py`, `t1_authorization.py` | `Sources.ref_exists` usa `git show-ref --verify -q` y conserva los códigos de `--exists`: 0 existe, 2 no existe, otro valor es un error. |
| I-3 | `scripts/revisar.py`, `extract.py`, `acceptance.py`, `evaluate.py` | Si falta `tomllib`, se importa `tomli`, que tiene la misma interfaz. |
| 5 | `tools/stubgen/gen_c.py`, `vga.c`, `i8042.c` | `stubgen` define `GEN_SLOT_IOPORT_<SERVIDOR>_<PRIMER PUERTO>` para cada rango. `vga.c` usa `GEN_SLOT_IOPORT_CONSOLE_3D4`, e `i8042.c` usa `_60` y `_64`. Se quitaron las macros `CONSOLA_RANGO_*`. |
| 16 | `scripts/test-h8i.sh`, `h8i_comprobar.py`, `h8_vnc.py`, `ci.sh` | Sin `--manual`, la prueba corre sin ventana, envía las teclas por VNC y comprueba cada una por COM2. Esa fase está en `run-B`. Con `--manual`, abre la ventana y agrega la demostración. |
| 9 | `servers/console/README.md` | En la imagen VGA, `com1` y `rafaga_max` cuentan bytes del backend VGA, 2 por celda. `redibujos` cuenta los dibujos completos de 2000 celdas. La IDL no cambió. |

- No se tocaron el conocimiento publicado, sus fuentes ni
  `docs/conocimiento/`.
- **Pruebas nuevas:**
  - `knowledge/tests/test_i3.py` (3 pruebas): una ref que existe da 0, una
    que no existe da 2, y una ref rota o un directorio que no es un
    repositorio dan otro valor. Donde git tiene `--exists`, los dos métodos
    coinciden. Además prueba el respaldo con `tomli`.
  - `tools/stubgen/tests/test_ioports_nombres.py` (5 pruebas): nombres de
    producción, `h8v`, `h8t`, `h8i` sin COM1, otro orden de los rangos y un
    rango ausente.
  - **[OBS]** Las 8 pruebas pasan. Las de I-3 pasan con Python 3.15 y con
    Python 3.10.22.
- **Reintento de la captura VNC (`23e5f82`):** **[OBS]** sin ventana, Fusion
  cerró la primera conexión después del pedido de la imagen, justo al
  arrancar la VM. La primera corrida falló por eso, aunque las 41 teclas
  dieron lo esperado (`out/mant-H8/test-h8i-B.txt`, no versionado). Ahora
  `h8_vnc.py captura` reintenta hasta 5 veces, con 2 s de pausa. En la
  corrida de CI bastó un reintento (`h8i-B/`). El envío de teclas no
  necesitó reintento.

## 2. I-3: la prueba con git 2.34 está pendiente

La línea de comparación se guardó antes del cambio. Se corrieron las seis
operaciones de `knowledge/query/context.py` sobre D-275: `entidad`,
`vigencia`, `dependencias`, `impacto`, `preparar` y `incertidumbres`.

- **[OBS]** Después del cambio, las 12 salidas (JSON y error estándar) son
  idénticas byte a byte a las de antes. Esto vale con Python 3.15.0 y con
  Python 3.10.22, que usa `tomli` 2.5.0. Las dos corridas usaron git 2.50.1
  (`i3/salidas-sha256.txt`).
- **[OBS]** Con git 2.50.1, `show-ref --verify -q` sale con 1 si la ref no
  existe y con 128 en un error. `test_i3` lo comprueba frente a `--exists`.
- **No sé** si git 2.34 da los mismos códigos: no lo probé. **[INF]** Lo
  espero, porque `--verify` es mucho más antiguo que `--exists`, pero es una
  inferencia.
- No hay git 2.34 en este Mac. La imagen `ubuntu:22.04` no se pudo
  descargar: Docker se quedó colgado en el proxy. Compilar git 2.34.1 desde
  kernel.org fue bloqueado por el control de permisos, y no lo eludí.

Opciones:

1. **Me das permiso para compilar git 2.34.1 en el directorio temporal
   (recomendada):** es una compilación local, sin instalar nada. Repito las
   seis operaciones y `test_i3` con ese git.
2. **Descargas tú `ubuntu:22.04`** (`docker pull ubuntu:22.04`), que trae
   git 2.34.1 y Python 3.10. Corro allí las seis operaciones.
3. **La pruebas tú** en la máquina donde apareció I-3.

`docs/incidencias.md` deja I-3 como «corrección aplicada… Falta la prueba
con git 2.34».

## 3. `ci.sh --run` y línea de base

- **Línea de base:** antes de correr guardé en `out/baseline-mant-H8/` las
  81 salidas del cierre de H8, copiadas de `out/baseline-H8-R6/`.
- **[OBS]** `scripts/ci.sh --run` sobre `23e5f82` terminó con «ci: OK» en
  todos los pasos (`ci-resumen.txt`):
  - 27 de 27 conjuntos de pruebas del host con ASan y UBSan;
  - `build-A`, `build-B`, análisis y reglas de arquitectura sin hallazgos
    nuevos, con las mismas excepciones que antes (6, 3 y 18);
  - `run-A`, que incluye `h8v` y `h8t`, y `run-B`, que ahora incluye `h8i`.
  - El árbol estaba limpio, salvo los archivos ajenos de
    `docs/conocimiento/` y `docs/investigacion/h9/` (`ci-commit.txt`).
- **[OBS] Comparación con `out/baseline-mant-H8/`**
  (`compare-baseline-resumen.txt`): 80 archivos comunes y 4 con
  diferencias, todas ya aceptadas:
  - `A-h6s.com1.log` y `B-h6s.com1.log`: la salida nueva es un prefijo
    exacto de la base, por los redibujos del caso 15.
  - `B-h6b.com2.log`: cambian los ns de `ldt cerrojo` y la línea `time: tsc
    hz`, que es la frecuencia medida del reloj.
  - `B-h6bk.com2.log`: en 104 líneas solo cambian los bytes 6 a 9 de
    `KBDKEYINFO`, que son el campo `time`. Además cambia la línea `time: tsc
    hz`.
  - Todos los demás COM1 son iguales, incluidos los de `h8v` y `h8t`.
- **Archivos nuevos:** `B-h8i.com1.log` (0 bytes, la imagen no tiene COM1)
  y `B-h8i.com2.log`. No estaban en la base porque `h8i` no corría en
  `run-B`.
- **[OBS] `h8i` en `run-B`** (`h8i-B/resumen.txt`): las 41 teclas por VNC
  dieron lo esperado. `ECO.EXE` terminó con Esc y código 0. COM2 no tiene
  líneas de fallo. El VNC escuchó solo en `127.0.0.1:5971`
  (`h8i-B/vnc-escucha.txt`).
- **Binarios:** `sha256-binarios.txt` tiene los SHA-256 de los kernels, las
  root tasks, las ISO de B y los ejecutables y DLL del invitado (147
  archivos).

## 4. Lo que no se resolvió

- **Pruebas de `knowledge/` que ya fallaban:** `knowledge/tests/test_context.py`
  tiene 1 fallo y 2 errores, y `test_t1_r3.py` no importa `test_t1_r1`.
  **[OBS]** Con `git stash` comprobé que fallan igual en `3450821`, antes de
  este trabajo. No las toqué. No forman parte de `ci.sh`.
- **Puerto auxiliar:** la fase automática no busca el par «x» y «m». Esa
  comprobación queda en la fase manual, como decidió la revisión de R5.

## 5. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `ci-commit.txt`, `ci-resumen.txt` | Commit y resumen de `ci.sh --run` |
| `compare-baseline-resumen.txt` | Una línea por archivo de la comparación con `out/baseline-mant-H8/` |
| `sha256-binarios.txt` | SHA-256 de los binarios de la corrida |
| `h8i-B/` | Corrida automática de `h8i` dentro de `run-B`: registros, capturas, resultados, `commit.txt` y `sha256.txt` |
| `i3/salidas-sha256.txt` | Versiones usadas y SHA-256 de las 36 salidas de `context.py` (antes, después y con Python 3.10) |
