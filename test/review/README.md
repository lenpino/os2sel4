# Reproducciones de la revisión incremental

Pruebas dirigidas de [docs/revision-bugs](../../docs/revision-bugs/README.md).
Ejecutan código real con servicios externos simulados. No modifican el código
de producción ni arrancan invitados. Las aserciones expresan el comportamiento
correcto: actualmente las cuatro ejecuciones fallan.

Desde macOS, con Docker disponible y la imagen del proyecto construida:

```sh
scripts/test-host.sh
docker run --rm -v "$PWD:/os2sel4" -w /os2sel4 os2sel4-build make -C test/review all
docker run --rm -v "$PWD:/os2sel4" -w /os2sel4 os2sel4-build python3 test/review/run.py
```

La primera instrucción prepara código generado y fixtures y ejecuta la suite
existente. Si ya se ejecutó sobre la misma revisión, bastan las otras dos.
En el contenedor se puede usar directamente:

```sh
make -C test/review all
python3 test/review/run.py
```

El ejecutor guarda logs y códigos en `out/review/`. Devuelve 1 si algún caso
falla y 0 solamente si todos pasan. Una terminación por SIGABRT aparece como
-6 en el JSON de Python; ThreadSanitizer usa 66. Una falla de infraestructura
también puede producir un código distinto de cero: revisar siempre el log.

| Comando individual, dentro del contenedor | Hallazgo |
| --- | --- |
| `out/review/exec_terminate` | BUG-001 |
| `out/review/objects_retry close` | BUG-002, cierre |
| `out/review/objects_retry exit` | BUG-002, salida |
| `TSAN_OPTIONS=halt_on_error=1:exitcode=66 out/review/objclient_race` | BUG-003 |

`objects_retry.c` incluye los handlers reales para preparar su tabla privada;
los demultiplexores tienen sustitutos que abortan si llegan a ejecutarse.
La prueba llama directamente a los handlers y usa `tabla.c` y `objref.c`
reales. `exec_terminate.c` reutiliza los servicios simulados y fixtures de
`test/os2exec`. La prueba concurrente usa pthreads y compila con ThreadSanitizer;
las otras usan AddressSanitizer y UndefinedBehaviorSanitizer.

## Revisión incremental de S11

Estado en `5fd1297`: las cuatro reproducciones del generador y los dos casos
de tablas pasan sin modificar los reproductores. La
[verificación de cierre](../../docs/revision-bugs/cierre-s11-2026-11-10.md)
conserva los resultados y los logs. La tabla de abajo muestra el estado
histórico en `31b572c`.

Las pruebas de S11 se ejecutan por separado de BUG-001 a BUG-003. Generan su
propio código en `out/review-s11/gen`, sin editar la implementación de producción.
Desde la raíz del repositorio en macOS:

```sh
docker run --rm -v "$PWD:/os2sel4" -w /os2sel4 os2sel4-build make -C test/review -f s11.mk run
docker run --rm -v "$PWD:/os2sel4" -w /os2sel4 os2sel4-build python3 test/review/s11_tables.py
```

Son comandos independientes: el primero devuelve un error de Make mientras
alguna de sus cuatro reproducciones falle; el segundo devuelve 1 mientras
falle alguno de los dos casos de mapeo. Ambos guardan logs y JSON de resultados
en `out/review-s11/`. Una falla de compilación o infraestructura también da
error: revisar siempre el log antes de atribuirlo a un bug.

| Caso | Hallazgo | Resultado en `31b572c` |
| --- | --- | --- |
| `race` | BUG-004 | Falla: A escribe en la ventana de B |
| `native-short` | BUG-005 | Falla: acepta `OK` sin el contador |
| `monitor-truncated` | BUG-006 | Falla: copia residuos sin segmento de salida |
| `native-truncated` | BUG-006 | Falla: copia residuos sin segmento de salida |
| `tables-8` | BUG-007 | Falla: colisión de tablas con dos procesos |
| `tables-16` | Control de BUG-007 | Pasa |

Para ejecutar un caso del generador después de compilarlo:

```sh
out/review-s11/s11_generated race
```

El caso concurrente usa mutex y condición para reproducir exactamente el
intercalado de dos llamadas válidas. `s11_tables.py` compila la implementación
real de memoria con la IDL actual en configuraciones de 16 y 8 ranuras. El
backend simulado incorpora en el reproductor la comprobación de tabla ya
ocupada del kernel; no cambia el simulador original. Todo se compila con UBSan.

## Revisión incremental de S12

Estado en `9c48bfc`: el reproductor original de BUG-008 pasa sin cambios,
con 24 comprobaciones y 0 fallas. Véase la
[verificación de cierre](../../docs/revision-bugs/cierre-bug008-2026-11-13.md).
Los resultados de `292399f` descritos debajo conservan la evidencia histórica.

[BUG-008](../../docs/revision-bugs/componentes/objects-s12.md) se reproduce con
los handlers y la tabla reales de `objects`, y el entorno simulado existente
de `test/objects/test_objects.c`. El dueño rechaza una apertura legítima por
archivo inexistente y está preparado para aceptar la siguiente.

```sh
docker run --rm -v "$PWD:/os2sel4" -w /os2sel4 os2sel4-build make -C test/review -f s12.mk run
```

El código generado y los ejecutables se guardan en `out/review-s12/`.
La prueba compila con ASan y UBSan. En `292399f`, el control sin rechazo
devuelve `OK`, pero el caso con rechazo devuelve `NOT_FOUND` también en la
apertura siguiente, sin contactar otra vez al dueño. Resultado: 24
comprobaciones y 2 fallas; el ejecutable devuelve 1 y Make, 2.

La ejecución puede registrarse desde el contenedor con:

```sh
make -C test/review -f s12.mk run > out/review-s12-objects.log 2>&1
```

Las comprobaciones expresan el comportamiento correcto y deben pasar tras
una corrección. Una falla de compilación o infraestructura también produce
un retorno distinto de cero; comprobar siempre el log.

## Revisión de H7 y H7b

Desde la raíz del repositorio, con los encabezados y demultiplexores
generados en `out/gen` por `scripts/stubgen.sh`:

```sh
review="$PWD/out/review-h7-h7b-2026-12-10"
gen="$PWD/out/gen"
make -C test/objects OUT="$review/objects" all
cc -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
  -fno-sanitize-recover=all -Iservers/objects -Itest/host -Ilib/srvloop \
  -I"$gen/include" -I"$gen/client" -I"$gen/servers/objects" \
  test/review/h7_herencia.c "$review/objects/objects.o" servers/objects/tabla.c \
  "$gen/servers/objects/gen_objects_demux.c" \
  "$gen/servers/objects/gen_proclife_demux.c" -o "$review/h7_herencia"
cc -std=c11 -Wall -Wextra -Werror -Wno-unknown-pragmas -O1 -g \
  -fsanitize=address,undefined -fno-sanitize-recover=all \
  test/review/h7b_primera_causa.c -o "$review/h7b_primera_causa"
"$review/h7_herencia"
"$review/h7b_primera_causa"
```

Ambos casos devuelven 1 cuando reproducen sus fallos en el árbol revisado.
Los resultados esperados y observados están en el
[informe de H7 y H7b](../../docs/revision-bugs/h7-h7b-2026-12-10.md).
