# H7 R1: volúmenes en `files`

Spec H7, R1 (D-280 a D-283, D-288 y D-289; Spec SF). Informe de cierre de
la ronda; no empieza R2.

**Resumen.**
- `files` tiene ahora un LFS y dos PFS (`ram` y `bootfs`), retenciones de
  ejecutables en uso y la apertura neutral; la fachada traduce `C:` y `D:` y
  los bits de `DosOpen`.
- `ABREEXE` corre dual en la imagen `h7` y coincide con ArcaOS salvo las
  diferencias clasificadas; `wtouch` de N4 da la salida de ArcaOS byte a
  byte.
- `scripts/ci.sh` y `test-h7.sh` en verde; las pruebas y referencias de S12
  dan lo mismo que antes.

## 0. Lo que informo

No hay decisiones pendientes. Informo una diferencia con lo que se anticipó
en la decisión de `ABREEXE`: `solo_nombre` da 110 y no 2, y `argv0` también
difiere por la misma causa (sección 4).

## 1. Qué se implementó (por punto del alcance)

1. **LFS y PFS (D-283).** `lib/files/files.c` es el LFS: volúmenes, rutas
   `/<volumen>/<nombre>`, objetos abiertos, compartición, retenciones,
   reservas y posiciones. `lib/files/pfs.h` es la interfaz LFS ↔ PFS: cada
   volumen declara sus capacidades (solo lectura, conservación del nombre,
   comparación, longitud de un nombre, tamaño máximo) y los datos cruzan
   solo como copias a búferes del llamador. `lib/files/ram.c` es el
   almacenamiento que antes estaba en `files.c`, sin cambios de lógica.
   `lib/files/bootfs.c` lee el CPIO. No hay servidores nuevos; la única
   operación de IPC nueva es `files.hold`, que decidió D-289.
2. **Volúmenes (D-288).** `files` monta `ram` y `bootfs`. La root task mapea
   el CPIO también en `files` (`bootfs = true` en `idl/servers.toml` y en
   las imágenes de prueba con `files`). El lector CPIO es `roottask/cpio.c`,
   el mismo del cargador (`lib/os2exec/servicios.c`).
3. **Apertura neutral (D-281).** `idl/core/objref.toml` define
   `OPEN_EXISTING`, `OPEN_REPLACE`, `OPEN_CREATE`, `MODE_READ`,
   `MODE_WRITE`, `MODE_DENY_READ`, `MODE_DENY_WRITE`, `MODE_DEVICE` y las
   tres acciones, como `[[constant]]`; `stubgen` las genera en
   `include/gen_objref_const.h`. El campo `flags` de `objref.open` y
   `objects.open` pasa a llamarse `disposition`. La fachada traduce:
   `fsOpenFlags` con la tabla `values` del mapa, y `fsOpenMode` con su tabla
   `bits` (los rechazos con 87 no cambian) seguida de la conversión
   `monitor.open_mode` (`os2name_modo`). `files` no conoce ningún bit de
   OS/2.
4. **Nombres por volumen (D-282).** `lib/os2name` dejó de pasar a
   mayúsculas: entrega `/ram/<nombre>` (o `/bootfs/<nombre>` con `D:`) tal
   como lo escribió el programa. `ram` conserva la forma escrita al crear y
   compara sin distinguir mayúsculas ASCII; `bootfs` conserva el nombre del
   CPIO.
5. **Ruta del módulo (D-152, D-288).** El entorno lleva `D:\<NOMBRE>` en
   mayúsculas, y `DosQueryModuleName` (DOSCALLS 320, `os2proc.query_module_name`)
   devuelve lo mismo, con 6 para un `hmod` que no es del proceso y 24 si la
   ruta y su cero no caben. `pObjname` de D-203 no existe todavía en
   os2sel4 (llega con `DosExecPgm` en R2); usará la misma constante
   (`OS2EXEC_UNIDAD`). El directorio actual sigue en `C:\` y
   `QSV_BOOT_DRIVE` en 3.
6. **Retenciones (D-289).** `files.hold` es un protocolo que implementa
   `files`, para que compilen las imágenes sin `files` (allí no hay
   implementadores y no hay retenciones). `os2` retiene el EXE y cada DLL,
   lectura con «deny write», después de cargar y antes de preparar el primer
   hilo: una llamada por instancia (`p->retenciones`, la cuenta de D-289, 5).
   Un fallo termina el proceso con `START_FAILED`, y `proclife.exit` libera
   lo retenido. Escribir en un archivo del bootfs que no está en uso da 5.
7. **Invariante de D-280 (2).** El cargador sigue leyendo el CPIO.
   `test_volumenes` compara, por cada archivo de la raíz de un CPIO, los
   bytes de la entrada que ve el cargador con los que lee `files` por
   `/bootfs/<NOMBRE>`.

## 2. Pruebas

- **Host (ASan y UBSan):** `test/files` (`test_files`, `test_compartir` y
  el nuevo `test_volumenes`), `test/os2name` (con `os2name_modo`),
  `test/os2exec` (retenciones, fallo de una retención y
  `os2exec_nombre_modulo`), `test/host/test_doscalls.c` (el despacho de
  `DosOpen` con la traducción) y `tools/stubgen/tests/test_h7.py`
  (constantes, conversión después de la tabla y el protocolo sin
  implementadores).
- **Sin cambio de comportamiento:** `test_files` y `test_compartir`
  conservan sus entradas OS/2 y sus valores esperados de S12; ahora pasan
  por la traducción de la fachada (`test/files/os2abrir.h`). Dan 663 y 871
  comprobaciones sin fallas, como antes de R1.
- **`scripts/ci.sh`:** OK (test-host, sanitizadores 23 de 23, build-A,
  build-B con la imagen nueva `h7`, análisis sin hallazgos nuevos y
  arquitectura sin hallazgos nuevos).
- **B:** la VM de ArcaOS estaba en pausa en cada corrida, comprobado con
  `VBoxManage` (`VMState="paused"`).
- **Calidad (SQ).** Métricas con `--previous out/calidad/metricas-cierre-H6b.json`
  (copia en `out/calidad/metricas-h7-r1.json`):
  - Cobertura de `lib/files`: 98,3 % de líneas y 92,9 % de ramas (97,7 % y
    92,1 % en el cierre de H6b), con 484 líneas medidas en lugar de 306.
    `lib/os2name` cubre todas sus líneas; total del proyecto, 86,1 % de
    líneas (85,9 %).
  - Estilo de cppcheck, que no bloquea (D-238): 264 hallazgos, 8 más que en
    H6b (256): 2 `constParameterCallback` (las funciones del PFS reciben
    `void *ctx` sin `const`, por la firma común), 3
    `knownConditionTrueFalse` y 3 `variableScope`, en `lib/files`,
    `lib/os2exec` y el código generado.
  - Mutación de `lib/files`, que ahora incluye `ram.c` y `bootfs.c`
    (`out/calidad/mutacion-h7-r1.txt`): 79,5 % (124 muertos, 32
    sobrevivientes, 11 inválidos), frente a 83,8 % en H6b con 111 mutantes
    válidos. Agregué pruebas de borde (ruta de 264 bytes, `tam_max`, la
    letra `z`, un nombre de un byte en el CPIO). Los 32 restantes son de dos
    clases: igualdades en bordes donde los dos lados dan el mismo resultado
    (por ejemplo, `cbfile > antes` con `cbfile == antes`, o leer 0 bytes al
    final del archivo), y recorridos de tablas (`< MAX` por `<= MAX`) cuyo
    elemento de más cae dentro de la misma estructura, que ASan no detecta.
    No los convertí en pruebas.
  - `check-arquitectura`: 0 hallazgos nuevos, 16 excepciones.

## 3. `ABREEXE` dual (imagen `h7`)

`scripts/test-h7.sh B`: «ABREEXE terminó y coincide con la referencia»
(`s0-compare`: 42 líneas iguales), y el invariante de D-280 (2) sobre el
CPIO real de la imagen: 11 archivos con los mismos bytes.

**Verificado igual a ArcaOS:** las 12 aperturas del EXE en ejecución (lectura
con «deny write» o «deny none»: 0; las demás: 32), la apertura doble, la
apertura por la ruta en minúsculas, `cbName` de 4 y exacto (24) y el tamaño
del archivo (4621 bytes).

## 4. Diferencias clasificadas (`test/s0/abreexe/reglas.txt`)

| Campo | ArcaOS | os2sel4 | Clase |
| --- | --- | --- | --- |
| `nombres.modulo`, `tras_entorno` | `Y:\S0\ABREEXE.EXE` | `D:\ABREEXE.EXE` | Diferencia intencional (D-288) |
| `actual.disco_apiret`, `dir_apiret` | 0 | 1 | API pendiente de implementación (274 y 275 provisionales) |
| `actual.disco`, `actual.dir` | 25, `s0` | marca inicial, vacío | Diferencia de configuración (`C:\`, D-254, 4) |
| `solo_nombre.apiret` | 0 | 110 | Consecuencia conocida de la resolución de rutas (D-288) |
| `argv0.apiret` | 0 | 110 | Ídem |

- **110 y no 2.** La decisión anticipó `solo_nombre` = 2. Con
  `OPEN_ACTION_OPEN_IF_EXISTS`, un archivo que no existe da 110
  (`ERROR_OPEN_FAILED`) en os2sel4 y también en ArcaOS (S12, fila «Errores
  de DosOpen»). El nombre solo se busca en `C:\`, el volumen `ram`, donde no
  está.
- **`argv0` también.** `argv0` es «ABREEXE.EXE», relativo, así que tiene la
  misma consecuencia; no estaba en la lista de la decisión. Lo clasifiqué
  igual que `solo_nombre`.
- Los campos que solo escribe una apertura correcta (`accion`, `leer`,
  `bytes`, `fin`, `tam`) de esos dos casos se excluyen.

## 5. N4

`scripts/test-n4.sh B` y comparación byte a byte con la corrida de ArcaOS
(`docs/investigacion/h5/2026-11-13/n4/arcaos/`), con el método de
`docs/revisiones/hito6b-utilidad.md` (COM1 sin la línea `S7 consola`, contra
los handles 1 y 2): los tres programas dan 3619 bytes idénticos, y `wtouch`
sus 1148 bytes y el código 1.

- **Verificado:** `wtouch` llama ahora además a NLS 5 y DOSCALLS 230
  (provisionales, camino de D-23) y su salida es la de ArcaOS.
- **Inferido:** que `wtouch` abre su ejecutable por la ruta completa del
  entorno (`D:\WTOUCH.EXE`). En H6b abría `\WTOUCH.EXE`, lo que la fachada
  de entonces obtenía de `C:\WTOUCH.EXE`; con esa forma relativa, hoy
  buscaría en `C:\` y fallaría. No registré la apertura.
- **Riesgo de D-288 (programa que busca sus archivos en el directorio
  actual):** no apareció en N4.

## 6. Otros cambios necesarios

- `stubgen`: `[[constant]]` por servicio; `monitor.open_mode` admitida
  después de una tabla `bits`; el protocolo `files` exento de tener
  implementadores, como `xfer`; `GEN_IMPLEMENTS_*` vale `0u` sin
  implementadores.
- `api/errors.toml`: `ERROR_BAD_LENGTH` (24).
- Imágenes de prueba con `files` (`h5`, `h6`, `h6bk`, `n4`, `s12`, `s12n`):
  `bootfs = true` e `implements` con `files`. Las personalidades de prueba
  de `s4` y `s10p` responden 6 a `query_module_name`.
- `s12n` (cliente nativo de `files`): usa las constantes neutrales y la ruta
  `/ram/`.
- `scripts/s6b_comprobar.py`: la ruta del entorno pasa a `D:\ENTRADA.EXE`.
- La instrumentación de `h6bk` conserva el formato de su línea (`\` delante
  del nombre).
- `HIJOS`: el caso `async_vivo` (pendiente de R0 antes de R2). La primera
  versión, con un hijo que esperaba una señal del padre, corrió en ArcaOS el
  25 de noviembre de 2026 (`docs/investigacion/s0/2026-11-25/`, `d48ecc7`) y
  no distinguía si la espera se bloqueaba. El caso se rehízo sin señal
  (`20a6961`) y corrió otra vez (`docs/investigacion/s0/2026-11-25b/`,
  `830071f`). Los demás casos no cambiaron en ninguna de las dos corridas.
  - **Verificado:** con el hijo de `EXEC_ASYNC` vivo, `DosWaitChild(NOWAIT)`
    sobre su PID da 129. `DosWaitChild(WAIT)` no vuelve antes de que el hijo
    escriba su marca, y devuelve 128 sin `RESULTCODES`. Después, cualquier
    espera sobre ese PID da 128.
  - **Inferido:** que `WAIT` dura exactamente hasta la salida del hijo.
  - **Documentado:** `cp1.inf` (`toc:1949`) dice que `DosWaitChild` espera
    también a los hijos sin código de resultado. No fija el APIRET: el 128
    es observado.
  - No contradice D-286; el visto bueno es del 25 de noviembre de 2026.

## 7. Verificado, inferido y desconocido

- **Verificado:** lo de las secciones 2 a 5, con los registros de
  `out/ci/`, `out/B-h7/` y `out/B-n4/`.
- **Inferido:** que el reemplazo conserve el nombre en `ram` (decisión
  aceptada; no observable en H7); la ruta con que `wtouch` abre su
  ejecutable.
- **Desconocido:** el error de ArcaOS al abrir con escritura un archivo de
  un medio de solo lectura (D-289, 4, provisional). El resultado de
  `async_vivo`, que figuraba aquí, quedó resuelto en la sección 6.
