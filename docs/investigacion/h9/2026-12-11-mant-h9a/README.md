# Mantenimiento entre R2 y R3 de H9a: `pipefail` y `grep -q`

- Spec H9, nota entre R2 y R3 de H9a (`docs/specs/H9.md`, agregada en
  `3725719`). Aprobado por el promotor.
- Fecha: 11 de diciembre de 2026. Empezó después del cierre de R2 de H9a
  (`b55e64a`, aprobado con la precisión de D-331 de `8e4d2e1`).
- Código: `f4d40ce` (`vnc_solo_local`) y `cf5f9a7` (BUG-015 y sus
  repeticiones).
- Estado: **completo, para revisión antes de R3 de H9a.** Queda una
  pregunta para el promotor (sección 7).
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[INF]** es lo que infiero; **[DESC]** es lo que no sé.

**Resumen.** `vnc_solo_local` ya no usa tuberías, y cualquier error da «no
local». Los guiones de imagen buscan sus marcadores con `log_contiene`,
donde `grep` lee el archivo, y `test-h6bm.sh` deja de ocultar errores.
`ci.sh --run` sobre `cf5f9a7` está en verde y la comparación con la línea
de base solo muestra las variaciones ya aceptadas (sección 5).

## 1. Lo pedido y dónde está

| Pedido | Dónde |
| --- | --- |
| 1. `vnc_solo_local` sin tubería | `scripts/common.sh`, `f4d40ce` |
| 2. BUG-015 y sus repeticiones | `scripts/common.sh` (`log_contiene`) y seis guiones, `cf5f9a7` |
| 3. Pruebas de host | `test/host/test_vnc_solo_local.py` y `test/host/test_bug015.py` |
| 4. Registro para las fichas | Secciones 2 y 3 de este informe |
| 5. Nada de H9a ni de `docs/conocimiento/` | Ningún commit toca `lib/bloques`, `servers/files`, `docs/revision-bugs/`, `test/review/` ni `docs/conocimiento/` |
| 6. Línea de base, `ci.sh --run` y evidencia | `out/baseline-mant-H9a/` y sección 5 |

## 2. Hallazgo nuevo: `vnc_solo_local` (para el promotor, sin ficha todavía)

- **Defecto.** La función terminaba con
  `! echo "$escucha" | awk '{print $4}' | grep -qvE "^127\.0\.0\.1\.$port$"`.
  Con `pipefail`, si `grep -qv` encuentra una dirección que no es
  127.0.0.1 y termina antes de que `awk` escriba todo, `awk` recibe
  SIGPIPE y la tubería devuelve 141. El `!` convierte ese 141 en éxito. Un
  puerto VNC que también escuchaba en otra interfaz pasaba entonces por
  local, y el guion enviaba teclas a un servidor VNC sin contraseña.
  Un fallo de `grep` (estado 2) tenía el mismo efecto.
- **[OBS] Reproducción.** La prueba
  `test_salida_grande_con_una_direccion_externa_primero` simula una salida
  de `netstat` de más de 1 MB cuya primera línea escucha en todas las
  interfaces. La función anterior, que la prueba conserva como control,
  devuelve 0. La nueva devuelve 1 (`pruebas-host.txt`).
- **[INF] Alcance real.** Con una sola línea por puerto, como en las
  corridas reales, `awk` termina antes que `grep` y el defecto no se
  manifiesta. Lo considero un defecto latente, no uno observado en una
  corrida.
- **Corrección (`f4d40ce`).** La tabla de `netstat` va a una variable. Si
  `netstat` falla, la función devuelve 1. Las líneas en escucha del puerto
  se seleccionan con `grep` sobre esa variable. Solo un `grep -qv` que
  termina con estado 1, es decir, que no encontró otra dirección en la
  cuarta columna, significa local. Los estados 0 y 2 significan «no
  local».
- **Pruebas** (`test/host/test_vnc_solo_local.py`, con un `netstat`
  simulado en el formato de macOS): solo 127.0.0.1 da local; 0.0.0.0 (como
  `*.5971` y en forma literal) da no local; `::` (`tcp6` y `tcp46` con
  `*.5971`, y `::.5971`) da no local; ninguna línea, solo la cabecera o
  otro puerto (`59710`) dan no local; un `netstat` que falla da no local.
- **[OBS] Corrida real.** En `ci.sh --run`, `test-h8i.sh` pasó la
  comprobación con la línea
  `tcp4 0 0 127.0.0.1.5971 *.* LISTEN` (`out/ci/run-B.log`, línea 9404).

## 3. BUG-015 y sus repeticiones (para actualizar la ficha `componentes/h8i.md`)

- **Corrección (`cf5f9a7`).** `scripts/common.sh` tiene
  `log_contiene REGEX ARCHIVO`, que es `grep -aqE` sobre el archivo, sin
  tubería, como `test-h7.sh` (línea 46). Un archivo ausente da falso. Los
  patrones están anclados al principio, así que el CR del final no
  importa.
- **Guiones corregidos:**
  - `test-h8i.sh`: `esperar_linea` (línea 80) y la comprobación de salida
    de ECO.EXE (línea 112). Es el BUG-015 de la ficha.
  - `test-h8.sh`, `esperar_linea`.
  - `test-h8t.sh` y `test-h8v.sh`, la espera de `H8T`/`H8V OK` o
    `FALLA`. El patrón básico `\(OK\|FALLA\)` pasa al extendido
    equivalente `(OK|FALLA)`.
  - `test-h9.sh`, `esperar_fin` (línea 61).
- **Repetición que no estaba en la lista: `test-h6bm.sh`.** `comprobar()`
  usaba `tr | grep -aE … | grep -avq …` dos veces. El `grep -avq` final
  termina en la primera línea que selecciona, que es justamente la de un
  error. El `grep` anterior recibe entonces SIGPIPE y la condición resulta
  falsa. **[OBS]** Con un error en COM2 seguido de más de 1 MB, la versión
  anterior devuelve «esperando las mediciones» y la nueva, «error en COM2».
  Lo mismo ocurre con un programa que termina con código 1
  (`controles.txt`). Ahora las líneas seleccionadas van a una variable y
  `grep -avq` las lee sin tubería; el segundo patrón acepta el CR antes
  del fin de línea.
- **[OBS] Reproducción de BUG-015.** La tubería de la ficha, sobre un log
  con el marcador al principio y 1 MB detrás, devuelve 141 con las etapas
  141 y 0 (`controles.txt`). `test_la_tuberia_anterior_da_por_ausente_el_marcador`
  lo comprueba como control, y `log_contiene` encuentra el marcador en el
  mismo log, con LF y con CRLF.
- **Prueba estática.** `test_ningun_guion_usa_tr_con_grep_q` falla si una
  línea de código de `scripts/*.sh` vuelve a tener
  `tr -d '\r' < … | grep -…q`, y comprueba que los cinco guiones usan
  `log_contiene`.

## 4. Tuberías con `grep -q` que quedan

- **`"$VMRUN" -T fusion list | grep -qF "$VMX"`**: 36 tuberías en 35
  guiones (`run-fusion.sh` y los `test-*.sh` de B; `test-h9.sh` tiene dos,
  líneas 91 y 121). Las dejo porque la salida está acotada: una cabecera y
  una línea por VM en marcha, muy por debajo del búfer de una tubería.
  **[INF]** `vmrun` termina de escribir antes de que `grep` lea, así que no
  puede recibir SIGPIPE. Si `vmrun` fallara, el resultado sería «la VM no
  está en marcha»: antes del arranque, el `start` posterior fallaría de
  forma visible; en la espera de la línea 121 de `test-h9.sh`, la espera
  terminaría antes.
- No queda ninguna otra tubería que termine en `grep -q` en
  `scripts/*.sh`. Busqué también las tuberías partidas en dos líneas.

### Hallazgo candidato fuera del alcance: `grep -m1` con `|| return 1`

- `en_orden` de `test-s3.sh` (línea 48), `test-s5.sh` (45), `test-s7.sh`
  (41) y `test-s8.sh` (45) usa
  `n=$(tr -d '\r' < "$log" | grep -anxF -m1 "$linea" | cut -d: -f1) || return 1`.
  `test-s4.sh` (40) usa la misma forma con `printf | tail` en lugar de
  `tr`.
- **[OBS]** Sobre un log con la línea buscada al principio y 1 MB detrás,
  la tubería devuelve 141 aunque `n` vale 1 (`controles.txt`). Con
  `|| return 1`, la línea encontrada cuenta como ausente. Es la misma
  clase de falla que BUG-015, con `-m1` en lugar de `-q`.
- **[INF]** Hoy no se manifiesta porque esos logs de COM2 son pequeños y
  esas pruebas pasan en `ci.sh --run`. No lo corregí porque el pedido
  era `grep -q`.
- Las tuberías `… | grep -aE -m1 … || true` de los demás guiones usan la
  salida y no el estado, así que dan el resultado correcto.

## 5. Cierre

- **[OBS] Línea de base:** `out/baseline-mant-H9a/`, las 83 salidas de
  `out/ci/serial/` de la corrida del cierre de R2 de H9a (sobre `6130351`),
  copiadas antes de cambiar nada.
- **[OBS] `scripts/ci.sh`** en verde antes de cada commit: sobre el estado
  de `f4d40ce` y sobre el de `cf5f9a7`.
- **[OBS] `scripts/ci.sh --run`** sobre `cf5f9a7` terminó en `ci: OK` a
  las 14:55:51Z (`ci-run-cierre.txt`). `test-host` pasó con 28 de 28
  conjuntos con ASan y UBSan; las pruebas de Python de `test/host` pasaron
  de 411 a 424, que son las 13 nuevas. Los builds de A y B, el análisis y
  la arquitectura no tuvieron hallazgos nuevos, y las corridas en A (QEMU)
  y en B (Fusion) pasaron. La VM de ArcaOS de VirtualBox estaba apagada
  (`VMState="poweroff"`).
- **[OBS] Comparación con la línea de base**
  (`compare-baseline-resumen.txt`): de 82 archivos, 78 son iguales con las
  reglas de `scripts/compare-baseline.py`. Los otros 4 son los mismos que
  en el cierre de R2, con variaciones de medición y de tiempo ya aceptadas
  (informe de R2 de H9a, sección 6.1). Los comprobé archivo por archivo:
  - `B-h6s.com1`: el COM1 nuevo es prefijo exacto, byte a byte, del de la
    línea de base, con menos redibujos.
  - `A-h6s.com1`: al revés, el de la línea de base es prefijo exacto del
    nuevo. Los 238 592 bytes de más son 8 redibujos que empiezan con
    `ESC[1;1H`, y cada uno aparece tal cual en la línea de base.
  - `B-h6b.com2`: 3 líneas, la calibración `time: tsc hz` y los ns de
    `ldt cerrojo publicar` y `ldt cerrojo retirar`.
  - `B-h6bk.com2`: las dos versiones tienen 12 378 líneas. Difieren la
    calibración `time: tsc hz` y 104 líneas `S0 VIOKBD.*` (95 `car_*` y 9
    `tecla_*`). En esas 104 líneas solo cambian los bytes 6 y 7 del campo
    `bytes`, que son la marca de tiempo.
- **[OBS]** `test-h8i.sh` corrió las rutas nuevas en B: la comprobación de
  VNC, la espera de ECO.EXE y la comprobación de salida, que envió Esc
  como prevé la fase automática (`out/ci/run-B.log`, líneas 9401 a 9469).
  `test-h8t.sh` y `test-h8v.sh` terminaron con `H8T OK A` y `H8V OK A`.
- **[DESC] Sin corrida real:** `test-h8.sh`, `test-h9.sh` y
  `test-h6bm.sh` no forman parte de `ci.sh --run`, así que sus cambios solo
  están cubiertos por las pruebas de host. Para `test-h6bm.sh`, la prueba
  ejecuta su `comprobar()` real; para los otros dos, solo la prueba
  estática y la de `log_contiene`.

## 6. Lo que no cambié

- `docs/revision-bugs/` y `test/review/`, que son trabajo del promotor sin
  commit, y `docs/conocimiento/`.
- `lib/bloques`, `servers/files` y nada de H9a.

## 7. Pregunta para el promotor

Necesito que decidas si corrijo ahora la variante con `grep -m1` de la
sección 4.

1. **Corregirla en este mantenimiento (recomendado).** Son cinco líneas
   de `en_orden` con la misma forma; se corrigen leyendo el archivo con
   `grep -anxF -m1` sin tubería y se prueban como BUG-015. Pide otro
   `ci.sh --run`, unos 35 minutos, antes de R3.
2. **Dejarla para después de R3.** Hoy no se manifiesta, y queda
   registrada aquí para una ficha.

## 8. Evidencia

| Archivo | Contenido |
| --- | --- |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` sobre `cf5f9a7` |
| `compare-baseline-resumen.txt` | Comparación con `out/baseline-mant-H9a/` |
| `pruebas-host.txt` | Las 13 pruebas nuevas en modo detallado, en macOS |
| `controles.txt` | BUG-015, `test-h6bm.sh` antes y después, y la variante con `-m1` |
